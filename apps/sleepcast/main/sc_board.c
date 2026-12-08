/* sleepcast's board glue (sc_board.h). */
#include "sc_board.h"

#include "bsp/esp-bsp.h"
#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "esp_check.h"
#include "esp_log.h"

static const char *TAG = "sc_board";

#define BOOT_GPIO GPIO_NUM_0   /* active low */
#define PWR_GPIO GPIO_NUM_3    /* high while PWR is held, through a BSS138 */

/* AXP2101 (I2C 0x34): the rail enables (DESIGN.md, hardware used). */
#define AXP2101_ADDR 0x34
#define REG_DCDC_ONOFF 0x80    /* bit 0: DCDC1, VCC3V3 (the ESP32 itself) */
#define REG_LDO_ONOFF0 0x90    /* bit 0: ALDO1, A3V3 (the codecs) */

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

static esp_err_t pmu_check(void)
{
    i2c_master_dev_handle_t pmu;
    const i2c_device_config_t cfg = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = AXP2101_ADDR,
        .scl_speed_hz = 400000,
    };
    ESP_RETURN_ON_ERROR(i2c_master_bus_add_device(bsp_i2c_get_handle(), &cfg, &pmu), TAG, "PMU device");
    uint8_t reg = REG_DCDC_ONOFF, dcdc = 0, ldo = 0;
    esp_err_t err = i2c_master_transmit_receive(pmu, &reg, 1, &dcdc, 1, 100);
    if (err == ESP_OK) {
        reg = REG_LDO_ONOFF0;
        err = i2c_master_transmit_receive(pmu, &reg, 1, &ldo, 1, 100);
    }
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "AXP2101 not responding (%s)", esp_err_to_name(err));
        i2c_master_bus_rm_device(pmu);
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
    i2c_master_bus_rm_device(pmu);
    return err;
}

esp_err_t sc_board_init(void)
{
    ESP_RETURN_ON_ERROR(bsp_i2c_init(), TAG, "I2C");
    (void)pmu_check();   /* logged; audio may still work without it */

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
    return ESP_OK;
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
