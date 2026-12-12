/* sleepcast's board glue (sc_board.h). */
#include "sc_board.h"

#include "bsp/esp-bsp.h"
#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "driver/temperature_sensor.h"
#include "esp_check.h"
#include "esp_log.h"

static const char *TAG = "sc_board";

#define BOOT_GPIO GPIO_NUM_0   /* active low */
#define PWR_GPIO GPIO_NUM_3    /* high while PWR is held, through a BSS138 */

/* AXP2101 (I2C 0x34): the rail enables (DESIGN.md, hardware used). */
#define AXP2101_ADDR 0x34
#define REG_DCDC_ONOFF 0x80    /* bit 0: DCDC1, VCC3V3 (the ESP32 itself) */
#define REG_LDO_ONOFF0 0x90    /* bit 0: ALDO1, A3V3 (the codecs) */
#define REG_STATUS1 0x00       /* bit 5: VBUS good; bit 3: battery present */
#define REG_STATUS2 0x01       /* bits 6:5 = 01: charging; bits 2:0: the charger's state */
#define REG_ADC_ENABLE 0x30    /* bit 0: battery voltage */
#define REG_VBAT_H 0x34        /* bits 4:0, with REG_VBAT_L: mV */
#define REG_VBAT_L 0x35
#define REG_ICC 0x62           /* the constant-current charge setting */
#define REG_BAT_PERCENT 0xA4
#define REG_IRQ_LEVEL 0x27     /* bits 3:2: how long PWR is held to switch off; 11 = 10 s */
#define PKEY_OFF_MASK 0x0C
#define PKEY_OFF_10S 0x0C

#define DEBOUNCE_POLLS 3       /* 3 polls of 10 ms */

typedef struct {
    gpio_num_t gpio;
    int active;                /* the level while pressed */
    bool down;                 /* debounced state */
    bool armed;                /* released at least once since boot */
    int count;                 /* polls the raw level has differed from `down` */
} button_t;

static button_t s_boot = { .gpio = BOOT_GPIO, .active = 0 };
static button_t s_pwr = { .gpio = PWR_GPIO, .active = 1 };
static i2c_master_dev_handle_t s_pmu;
static void (*s_on_wake)(void);
static temperature_sensor_handle_t s_tsens;

/* A level interrupt: fire once, then stay quiet until re-armed. */
static void on_button_isr(void *arg)
{
    gpio_intr_disable(((button_t *)arg)->gpio);
    if (s_on_wake) {
        s_on_wake();
    }
}

static esp_err_t pmu_rd(uint8_t reg, uint8_t *val)
{
    return s_pmu ? i2c_master_transmit_receive(s_pmu, &reg, 1, val, 1, 100) : ESP_ERR_INVALID_STATE;
}

static esp_err_t pmu_check(void)
{
    i2c_master_dev_handle_t pmu;
    const i2c_device_config_t cfg = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = AXP2101_ADDR,
        .scl_speed_hz = 400000,
    };
    ESP_RETURN_ON_ERROR(i2c_master_bus_add_device(bsp_i2c_get_handle(), &cfg, &pmu), TAG, "PMU device");
    s_pmu = pmu;
    uint8_t dcdc = 0, ldo = 0;
    esp_err_t err = pmu_rd(REG_DCDC_ONOFF, &dcdc);
    if (err == ESP_OK) {
        err = pmu_rd(REG_LDO_ONOFF0, &ldo);
    }
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "AXP2101 not responding (%s)", esp_err_to_name(err));
        i2c_master_bus_rm_device(pmu);
        s_pmu = NULL;
        return err;
    }
    ESP_LOGI(TAG, "AXP2101 rails: DCDC %02x (DCDC1 %s), LDO %02x (ALDO1 %s)", dcdc, dcdc & 1 ? "on" : "off", ldo,
             ldo & 1 ? "on" : "off");
    if (!(ldo & 1)) {
        /* The codecs' rail. Nothing else is touched: DCDC1 powers the chip. */
        const uint8_t on[2] = { REG_LDO_ONOFF0, (uint8_t)(ldo | 1) };
        err = i2c_master_transmit(pmu, on, sizeof(on), 100);
        ESP_LOGI(TAG, "ALDO1 switched on: %s", esp_err_to_name(err));
    }
    /* PWR is the stop button: it switches the board off only when held its
     * longest, 10 s (as Muse sets it), not by a long press at bedtime. */
    uint8_t lvl = 0;
    if (pmu_rd(REG_IRQ_LEVEL, &lvl) != ESP_OK) {
        ESP_LOGW(TAG, "PWR hold-off unread: a long hold may switch the board off");
    } else if ((lvl & PKEY_OFF_MASK) != PKEY_OFF_10S) {
        const uint8_t off[2] = { REG_IRQ_LEVEL, (uint8_t)((lvl & ~PKEY_OFF_MASK) | PKEY_OFF_10S) };
        esp_err_t e = i2c_master_transmit(pmu, off, sizeof(off), 100);
        ESP_LOGI(TAG, "PWR held 10 s switches off (0x27: %02x -> %02x): %s", lvl, off[1], esp_err_to_name(e));
    } else {
        ESP_LOGI(TAG, "PWR held 10 s switches off (0x27: %02x)", lvl);
    }
    return err;   /* the device stays added: sc_board_power() reads it */
}

/* The ES7210 (the two mics): sleepcast never records, so it's powered down
 * for good at every boot. It shares ALDO1 with the speaker's codec, so the
 * rail stays on; the PMU keeps that rail, and so the chip's state, across
 * resets, so whatever an earlier app left running stops here. The sequence is
 * esp_codec_dev's es7210_stop(): every mic and PGA off, the analog and the
 * clocks off, then the chip's power down. */
#define ES7210_ADDR 0x40   /* 7-bit; esp_codec_dev's 0x80 is the 8-bit form */

static void mics_off(void)
{
    i2c_master_dev_handle_t adc;
    const i2c_device_config_t cfg = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = ES7210_ADDR,
        .scl_speed_hz = 400000,
    };
    if (i2c_master_bus_add_device(bsp_i2c_get_handle(), &cfg, &adc) != ESP_OK) {
        ESP_LOGW(TAG, "ES7210: no device");
        return;
    }
    static const uint8_t OFF[][2] = {
        { 0x47, 0xFF }, { 0x48, 0xFF }, { 0x49, 0xFF }, { 0x4A, 0xFF },   /* MIC1-4 power */
        { 0x4B, 0xFF }, { 0x4C, 0xFF },                                   /* MIC12, MIC34 power */
        { 0x40, 0xC0 },                                                   /* analog off */
        { 0x01, 0x7F },                                                   /* clocks off */
        { 0x06, 0x07 },                                                   /* power down */
    };
    esp_err_t err = ESP_OK;
    for (size_t i = 0; err == ESP_OK && i < sizeof(OFF) / sizeof(OFF[0]); i++) {
        err = i2c_master_transmit(adc, OFF[i], 2, 100);
    }
    uint8_t reg = 0x06, pd = 0;
    if (err == ESP_OK) {
        err = i2c_master_transmit_receive(adc, &reg, 1, &pd, 1, 100);
    }
    if (err == ESP_OK) {
        ESP_LOGI(TAG, "ES7210 (mics) powered down (0x06: %02x)", pd);
    } else {
        ESP_LOGW(TAG, "ES7210 (mics) not powered down: %s", esp_err_to_name(err));
    }
    i2c_master_bus_rm_device(adc);
}

esp_err_t sc_board_init(void)
{
    ESP_RETURN_ON_ERROR(bsp_i2c_init(), TAG, "I2C");
    (void)pmu_check();   /* logged; audio may still work without it */
    mics_off();
    const temperature_sensor_config_t tcfg = TEMPERATURE_SENSOR_CONFIG_DEFAULT(10, 80);
    if (temperature_sensor_install(&tcfg, &s_tsens) != ESP_OK) {
        s_tsens = NULL;   /* enabled only to read it: sc_board_power() */
    }

    const gpio_config_t boot = {
        .pin_bit_mask = 1ULL << BOOT_GPIO,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
    };
    const gpio_config_t pwr = {
        .pin_bit_mask = 1ULL << PWR_GPIO,
        .mode = GPIO_MODE_INPUT,
        .pull_down_en = GPIO_PULLDOWN_ENABLE,   /* the BSS138 drives it high while held */
    };
    ESP_RETURN_ON_ERROR(gpio_config(&boot), TAG, "BOOT GPIO");
    ESP_RETURN_ON_ERROR(gpio_config(&pwr), TAG, "PWR GPIO");
    for (button_t *b = &s_boot; b; b = b == &s_boot ? &s_pwr : NULL) {
        b->down = gpio_get_level(b->gpio) == b->active;
        b->armed = !b->down;   /* held at boot (PWR turned it on): not a press */
    }

    /* A press wakes the board: a level interrupt (light sleep wakes only on a
     * level), one-shot, re-armed by sc_board_arm_wake() once both are up. */
    esp_err_t err = gpio_install_isr_service(0);
    ESP_RETURN_ON_FALSE(err == ESP_OK || err == ESP_ERR_INVALID_STATE, err, TAG, "ISR service");
    ESP_RETURN_ON_ERROR(gpio_isr_handler_add(BOOT_GPIO, on_button_isr, &s_boot), TAG, "BOOT ISR");
    ESP_RETURN_ON_ERROR(gpio_isr_handler_add(PWR_GPIO, on_button_isr, &s_pwr), TAG, "PWR ISR");
    ESP_RETURN_ON_ERROR(gpio_wakeup_enable(BOOT_GPIO, GPIO_INTR_LOW_LEVEL), TAG, "BOOT wake");
    ESP_RETURN_ON_ERROR(gpio_wakeup_enable(PWR_GPIO, GPIO_INTR_HIGH_LEVEL), TAG, "PWR wake");
    gpio_intr_disable(BOOT_GPIO);
    gpio_intr_disable(PWR_GPIO);
    return ESP_OK;
}

void sc_board_set_wake(void (*on_wake)(void))
{
    s_on_wake = on_wake;
}

bool sc_board_vbus(void)
{
    uint8_t st1 = 0;
    return pmu_rd(REG_STATUS1, &st1) == ESP_OK && (st1 & 0x20);
}

bool sc_board_buttons_up(void)
{
    return !s_boot.down && !s_pwr.down;
}

void sc_board_arm_wake(void)
{
    gpio_intr_enable(BOOT_GPIO);
    gpio_intr_enable(PWR_GPIO);
}

void sc_board_power(char *line, size_t len)
{
    float chip = 0;
    bool have_chip = false;
    if (s_tsens && temperature_sensor_enable(s_tsens) == ESP_OK) {
        have_chip = temperature_sensor_get_celsius(s_tsens, &chip) == ESP_OK;
        temperature_sensor_disable(s_tsens);
    }
    uint8_t st1 = 0, st2 = 0, adc = 0, vh = 0, vl = 0, icc = 0, pct = 0, dcdc = 0, ldo = 0;
    esp_err_t err = pmu_rd(REG_STATUS1, &st1);
    if (err == ESP_OK) {
        pmu_rd(REG_STATUS2, &st2);
        pmu_rd(REG_ADC_ENABLE, &adc);
        pmu_rd(REG_VBAT_H, &vh);
        pmu_rd(REG_VBAT_L, &vl);
        pmu_rd(REG_ICC, &icc);
        pmu_rd(REG_BAT_PERCENT, &pct);
        pmu_rd(REG_DCDC_ONOFF, &dcdc);
        pmu_rd(REG_LDO_ONOFF0, &ldo);
    }
    static const char *const CHG[] = { "trickle", "pre-charge", "constant current", "constant voltage",
                                       "done", "not charging", "?", "?" };
    int n = snprintf(line, len, "chip %s%.1f C", have_chip ? "" : "? ", chip);
    if (err != ESP_OK) {
        snprintf(line + n, len - (size_t)n, "; PMU not responding (%s)", esp_err_to_name(err));
        return;
    }
    snprintf(line + n, len - (size_t)n,
             "; usb %s, battery %s %u mV %u%%; charger %s (%s); icc 0x%02x; adc 0x%02x; dcdc 0x%02x ldo 0x%02x;"
             " raw st1 0x%02x st2 0x%02x",
             st1 & (1u << 5) ? "yes" : "no", st1 & (1u << 3) ? "yes" : "no", (unsigned)(((vh & 0x1F) << 8) | vl),
             (unsigned)pct, (st2 & 0x60) == 0x20 ? "charging" : "idle", CHG[st2 & 7], icc, adc, dcdc, ldo, st1, st2);
}

/* One poll of one button: true on a debounced press. */
static bool poll(button_t *b)
{
    bool raw = gpio_get_level(b->gpio) == b->active;
    if (raw == b->down) {
        b->count = 0;
        return false;
    }
    if (++b->count < DEBOUNCE_POLLS) {
        return false;
    }
    b->count = 0;
    b->down = raw;
    if (!raw) {
        b->armed = true;
        return false;
    }
    return b->armed;
}

sc_button_t sc_board_poll_buttons(void)
{
    static bool pwr_pending;   /* both in one poll: PWR's press waits for the next */
    pwr_pending |= poll(&s_pwr);
    if (poll(&s_boot)) {
        return SC_BTN_BOOT;
    }
    if (pwr_pending) {
        pwr_pending = false;
        return SC_BTN_PWR;
    }
    return SC_BTN_NONE;
}
