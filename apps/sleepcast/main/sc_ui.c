/* sleepcast's screen (sc_ui.h). */
#include "sc_ui.h"

#include <math.h>
#include <stdatomic.h>

#include "bsp/display.h"
#include "bsp/esp-bsp.h"
#include "bsp/touch.h"
#include "driver/gpio.h"
#include "esp_attr.h"
#include "esp_check.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_lv_adapter.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_touch.h"
#include "esp_lv_adapter_input.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lvgl.h"
#include "sc_moon.h"
#include "sc_ring.h"
#include "sdkconfig.h"

static const char *TAG = "sc_ui";

#define CELL 7                        /* screen pixels per moon cell */
#define MOON_PX (SC_MOON_N * CELL)    /* 448, inside the 466 round panel */
#define DRIFT 8                       /* how far it shifts each time, each way, against burn-in */

typedef enum {
    UI_DARK,   /* panel at 0, LVGL paused */
    UI_ON,     /* the moon up: fading in, then breathing */
    UI_OUT,    /* fading out, then dark */
} phase_t;

/* CO5300 commands over the QSPI command path, as the BSP sends them. */
#define CO5300_CMD(c) ((0x02u << 24) | ((uint32_t)(c) << 8))
#define CO5300_SLPIN 0x10
#define CO5300_SLPOUT 0x11
#define CO5300_BRIGHTNESS 0x51
#define PANEL_SETTLE_MS 120   /* after sleep in or out, before the next command (as Muse waits) */
#define CST9217_MODE 0xD1
#define CST9217_DEEP_SLEEP 0x05   /* answers only its reset line after: Muse's screen-off on this board */

/* The touch controller (CST9217) is left in its normal mode while dark: a
 * touch has to pull INT low to wake the board. Its explicit modes don't allow
 * that (2026-12-09, on the board): "low power" (0xD1 0x0F, from the cst92xx
 * drivers, unverified there) holds INT low for good, read as an endless tap;
 * deep sleep (0xD1 0x05) answers only its reset line. In normal mode it drops
 * to a slow scan by itself when nothing touches it [A]: SensorLib knows a
 * command to disable that (REG_DIS_LOW_POWER_SCAN_MODE, 0xD106). */

static esp_lcd_panel_io_handle_t s_io;
static esp_lcd_touch_handle_t s_tp;
#if CONFIG_SC_TOUCH
static lv_indev_t *s_indev;
#endif
static lv_obj_t *s_moon;
static lv_obj_t *s_ring;     /* the battery ring, over the moon */
static lv_image_dsc_t s_moon_dsc;
static atomic_bool s_tapped;
static atomic_bool s_dark;
static bool s_paused;
static void (*s_on_wake)(void);

static phase_t s_phase = UI_DARK;
static uint32_t s_since;     /* when the current phase began */
static int s_from;           /* the brightness the current fade starts at */
static int s_level = -1;     /* the brightness last sent, percent */
static uint32_t s_out_ms;    /* how long the fade out takes */

static uint32_t now_ms(void)
{
    return (uint32_t)(esp_timer_get_time() / 1000);
}

static void panel_cmd(uint8_t cmd, const void *param, size_t len)
{
    esp_lcd_panel_io_tx_param(s_io, CO5300_CMD(cmd), param, len);
}

static void brightness(int pct)
{
    pct = pct < 0 ? 0 : pct > 100 ? 100 : pct;
    if (pct != s_level) {
        const uint8_t level = (uint8_t)(pct * 255 / 100);
        panel_cmd(CO5300_BRIGHTNESS, &level, 1);
        s_level = pct;
    }
}

/* The panel's own sleep: its controller stops driving the AMOLED. Plain
 * SLPIN/SLPOUT, as Muse does on this board; GRAM is kept, and the moon is
 * redrawn after SLPOUT anyway. */
static void panel_sleep(bool sleep)
{
    panel_cmd(sleep ? CO5300_SLPIN : CO5300_SLPOUT, NULL, 0);
    vTaskDelay(pdMS_TO_TICKS(PANEL_SETTLE_MS));
}


/* LVGL's click: a tap while the moon shows. */
static void on_click(lv_event_t *e)
{
    (void)e;
    atomic_store(&s_tapped, true);
}

#if CONFIG_SC_TOUCH
/* The touch line's interrupt (the LVGL adapter's ISR calls it). While dark
 * the line is a level-triggered wake source: take it once and tell main. */
static void IRAM_ATTR on_touch_irq(esp_lcd_touch_handle_t tp, void *ctx)
{
    (void)tp;
    (void)ctx;
    if (atomic_load(&s_dark)) {
        gpio_intr_disable(BSP_LCD_TOUCH_INT);
        atomic_store(&s_tapped, true);
        if (s_on_wake) {
            s_on_wake();
        }
    }
}
#endif

/* Dark: LVGL stops (task and tick: light sleep can come), the panel sleeps,
 * and with touch on, the touch line becomes a wake source. A touch on it
 * fires on_touch_irq once. */
static void go_dark(void)
{
    if (atomic_load(&s_dark)) {
        return;
    }
    s_paused = esp_lv_adapter_pause(1000) == ESP_OK;
    if (!s_paused) {
        ESP_LOGW(TAG, "LVGL didn't pause");
    }
    panel_sleep(true);
    atomic_store(&s_dark, true);
#if CONFIG_SC_TOUCH
    gpio_wakeup_enable(BSP_LCD_TOUCH_INT, GPIO_INTR_LOW_LEVEL);
    gpio_intr_enable(BSP_LCD_TOUCH_INT);
#endif
}

/* And back: the panel awake, the touch line as the touch driver set it
 * (falling edge), LVGL on. */
static void wake(void)
{
    if (!atomic_load(&s_dark)) {
        return;
    }
    atomic_store(&s_dark, false);
#if CONFIG_SC_TOUCH
    gpio_intr_disable(BSP_LCD_TOUCH_INT);
    gpio_wakeup_disable(BSP_LCD_TOUCH_INT);
#endif
    panel_sleep(false);
#if CONFIG_SC_TOUCH
    gpio_set_intr_type(BSP_LCD_TOUCH_INT, GPIO_INTR_NEGEDGE);
    gpio_intr_enable(BSP_LCD_TOUCH_INT);
#endif
    if (s_paused && esp_lv_adapter_resume() == ESP_OK) {
        s_paused = false;
    }
}

/* The CO5300 needs even-aligned update windows (KB §7), as the BSP rounds. */
static void round_area(lv_event_t *e)
{
    lv_area_t *a = lv_event_get_param(e);
    a->x1 &= ~1;
    a->y1 &= ~1;
    a->x2 |= 1;
    a->y2 |= 1;
}

#if !CONFIG_SC_TOUCH
/* Touch off (CONFIG_SC_TOUCH=n): the CST9217 into deep sleep for good, as
 * Muse puts it to sleep with the screen. Its INT line then stays high; a
 * sample of it goes to the log. Only its reset line would wake it. */
static void touch_off(void)
{
    const uint8_t mode = CST9217_DEEP_SLEEP;
    esp_err_t err = esp_lcd_panel_io_tx_param(s_tp->io, CST9217_MODE, &mode, 1);
    int low = 0;
    for (int i = 0; i < 20; i++) {
        vTaskDelay(pdMS_TO_TICKS(10));
        low += !gpio_get_level(BSP_LCD_TOUCH_INT);
    }
    if (err == ESP_OK) {
        ESP_LOGI(TAG, "touch off: CST9217 in deep sleep (INT low %d of 20)", low);
    } else {
        ESP_LOGW(TAG, "touch off: CST9217 didn't take deep sleep (%s)", esp_err_to_name(err));
    }
}
#endif

/* bsp_display_start(), step for step, keeping the panel IO handle the BSP
 * keeps to itself: the panel's sleep needs it. With touch off, the touch
 * controller is set up only to be put to sleep, and LVGL gets no input. */
static lv_display_t *display_start(void)
{
    const esp_lv_adapter_config_t adapter_cfg = ESP_LV_ADAPTER_DEFAULT_CONFIG();
    if (esp_lv_adapter_init(&adapter_cfg) != ESP_OK) {
        return NULL;
    }
    esp_lcd_panel_handle_t panel;
    const bsp_display_config_t panel_cfg = {
        .max_transfer_sz = BSP_LCD_H_RES * BSP_LCD_V_RES * BSP_LCD_BITS_PER_PIXEL / 8,
    };
    if (bsp_display_new(&panel_cfg, &panel, &s_io) != ESP_OK) {
        return NULL;
    }
    brightness(0);   /* the panel's init leaves it at full */
    const esp_lv_adapter_display_config_t disp_cfg = {
        .panel = panel,
        .panel_io = s_io,
        .profile = {
            .interface = ESP_LV_ADAPTER_PANEL_IF_OTHER,
            .rotation = ESP_LV_ADAPTER_ROTATE_0,
            .hor_res = BSP_LCD_H_RES,
            .ver_res = BSP_LCD_V_RES,
            .buffer_height = 50,
            .use_psram = true,
            .enable_ppa_accel = false,
            .require_double_buffer = true,
        },
        .tear_avoid_mode = ESP_LV_ADAPTER_TEAR_AVOID_MODE_NONE,
    };
    lv_display_t *disp = esp_lv_adapter_register_display(&disp_cfg);
    if (!disp) {
        return NULL;
    }
    lv_display_add_event_cb(disp, round_area, LV_EVENT_INVALIDATE_AREA, NULL);
    const bsp_display_cfg_t touch_cfg = {
        .touch_flags = { .swap_xy = 0, .mirror_x = 1, .mirror_y = 1 },
    };
    if (bsp_touch_new(&touch_cfg, &s_tp) != ESP_OK) {
        return NULL;
    }
#if CONFIG_SC_TOUCH
    const esp_lv_adapter_touch_config_t tp_cfg = ESP_LV_ADAPTER_TOUCH_DEFAULT_CONFIG(disp, s_tp);
    s_indev = esp_lv_adapter_register_touch(&tp_cfg);
    if (!s_indev) {
        return NULL;
    }
#else
    touch_off();
#endif
    if (esp_lv_adapter_start() != ESP_OK) {
        return NULL;
    }
    return disp;
}

/* The moon's cells, CELL x CELL pixels each, into an RGB565 image in PSRAM. */
static esp_err_t draw_moon(lv_obj_t *screen)
{
    static uint8_t cells[SC_MOON_N][SC_MOON_N];
    sc_moon_cells(cells);
    uint16_t *px = heap_caps_malloc(MOON_PX * MOON_PX * sizeof(uint16_t), MALLOC_CAP_SPIRAM);
    ESP_RETURN_ON_FALSE(px, ESP_ERR_NO_MEM, TAG, "moon image");
    uint16_t pal[SC_MOON_COLOURS];
    for (int i = 0; i < SC_MOON_COLOURS; i++) {
        pal[i] = lv_color_to_u16(lv_color_hex(SC_MOON_PALETTE[i]));
    }
    for (int y = 0; y < MOON_PX; y++) {
        for (int x = 0; x < MOON_PX; x++) {
            px[y * MOON_PX + x] = pal[cells[y / CELL][x / CELL]];
        }
    }
    s_moon_dsc = (lv_image_dsc_t){
        .header = {
            .magic = LV_IMAGE_HEADER_MAGIC,
            .cf = LV_COLOR_FORMAT_RGB565,
            .w = MOON_PX,
            .h = MOON_PX,
            .stride = MOON_PX * sizeof(uint16_t),
        },
        .data_size = MOON_PX * MOON_PX * sizeof(uint16_t),
        .data = (const uint8_t *)px,
    };
    s_moon = lv_image_create(screen);
    lv_image_set_src(s_moon, &s_moon_dsc);
    lv_obj_set_clickable(s_moon, false);   /* taps go to the screen */
    lv_obj_set_hidden(s_moon, true);
    return ESP_OK;
}

#define RING_WIDTH 4   /* px, at the very edge of the round glass (8 at first; owner: thinner) */

/* The battery ring: an arc the size of the screen, only its indicator drawn,
 * from 12 o'clock clockwise, 36 degrees a segment. Over the moon, which
 * drifts; the ring doesn't. */
static void make_ring(lv_obj_t *screen)
{
    s_ring = lv_arc_create(screen);
    lv_obj_set_size(s_ring, BSP_LCD_H_RES, BSP_LCD_V_RES);
    lv_obj_center(s_ring);
    lv_arc_set_rotation(s_ring, 270);
    lv_arc_set_bg_angles(s_ring, 0, 360);
    lv_arc_set_range(s_ring, 0, SC_RING_SEGMENTS);
    lv_arc_set_value(s_ring, 0);
    lv_obj_remove_style(s_ring, NULL, LV_PART_KNOB);
    lv_obj_set_style_pad_all(s_ring, 0, LV_PART_MAIN);
    lv_obj_set_style_arc_opa(s_ring, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_arc_width(s_ring, RING_WIDTH, LV_PART_INDICATOR);
    /* The stars' dark orange (owner: darker, to match), from the moon's own
     * palette, which moon_test checks has no blue. */
    lv_obj_set_style_arc_color(s_ring, lv_color_hex(SC_MOON_PALETTE[SC_MOON_STAR]), LV_PART_INDICATOR);
    lv_obj_set_style_arc_rounded(s_ring, false, LV_PART_INDICATOR);
    lv_obj_set_clickable(s_ring, false);
    lv_obj_set_hidden(s_ring, true);
}

void sc_ui_ring(int segments)
{
    if (!s_ring || bsp_display_lock((uint32_t)-1) != ESP_OK) {
        return;
    }
    if (segments < 0) {
        lv_obj_set_hidden(s_ring, true);
    } else {
        lv_arc_set_value(s_ring, segments > SC_RING_SEGMENTS ? SC_RING_SEGMENTS : segments);
        lv_obj_set_hidden(s_ring, false);
    }
    bsp_display_unlock();   /* LVGL redraws it while the moon is up; dark, the next moon does */
}

esp_err_t sc_ui_init(void)
{
    lv_display_t *display = display_start();
    ESP_RETURN_ON_FALSE(display, ESP_FAIL, TAG, "the display didn't start");
    ESP_RETURN_ON_FALSE(bsp_display_lock((uint32_t)-1) == ESP_OK, ESP_FAIL, TAG, "display lock");
    lv_obj_t *screen = lv_screen_active();
    lv_obj_set_style_bg_color(screen, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, 0);
    lv_obj_add_event_cb(screen, on_click, LV_EVENT_CLICKED, NULL);
    esp_err_t err = draw_moon(screen);
    make_ring(screen);
    lv_refr_now(NULL);   /* the black screen in the panel's memory */
    bsp_display_unlock();
    ESP_RETURN_ON_ERROR(err, TAG, "moon");

#if CONFIG_SC_TOUCH
    const esp_lv_adapter_touch_callbacks_t cbs = { .on_interrupt = on_touch_irq };
    if (esp_lv_adapter_set_touch_callbacks(s_indev, &cbs) != ESP_OK) {
        ESP_LOGW(TAG, "no touch callback: a tap won't wake the dark screen");
    }
#endif
    go_dark();
    return ESP_OK;
}

void sc_ui_set_wake(void (*on_wake)(void))
{
    s_on_wake = on_wake;
}

void sc_ui_glyph(uint32_t count)
{
    /* A different spot each time, within DRIFT of the centre, against burn-in. */
    int dx = (int)((count * 5u) % (2 * DRIFT + 1)) - DRIFT;
    int dy = (int)((count * 3u) % (2 * DRIFT + 1)) - DRIFT;
    const int64_t t0 = esp_timer_get_time();
    wake();
    if (bsp_display_lock((uint32_t)-1) == ESP_OK) {
        lv_obj_align(s_moon, LV_ALIGN_CENTER, dx, dy);
        lv_obj_set_hidden(s_moon, false);
        lv_refr_now(NULL);   /* drawn before it's lit: no flash of the last frame */
        bsp_display_unlock();
    }
    ESP_LOGI(TAG, "moon drawn in %d ms", (int)((esp_timer_get_time() - t0) / 1000));
    s_from = s_level < 0 ? 0 : s_level;   /* from where it is (a press mid-fade-out) */
    s_phase = UI_ON;
    s_since = now_ms();
}

void sc_ui_off(uint32_t fade_ms)
{
    if (s_phase != UI_ON) {
        return;
    }
    s_out_ms = fade_ms ? fade_ms : 1;
    s_from = s_level < 0 ? 0 : s_level;
    s_phase = UI_OUT;
    s_since = now_ms();
}

void sc_ui_tick(uint32_t now)
{
    const uint32_t t = now - s_since;
    const float fade = CONFIG_SC_GLOW_FADE_MS > 0 ? (float)CONFIG_SC_GLOW_FADE_MS : 1.0f;
    if (s_phase == UI_ON) {
        /* A slow breath between the two levels, starting at the low one; the
         * fade-in blends to it from wherever the panel was. */
        float breath = 0.5f - 0.5f * cosf(2.0f * (float)M_PI * (float)t / (float)CONFIG_SC_GLOW_PERIOD_MS);
        float glow = CONFIG_SC_GLOW_MIN + (CONFIG_SC_GLOW_MAX - CONFIG_SC_GLOW_MIN) * breath;
        float in = t < fade ? (float)t / fade : 1.0f;
        brightness((int)lroundf(s_from + (glow - s_from) * in));
    } else if (s_phase == UI_OUT) {
        float out = t < s_out_ms ? 1.0f - (float)t / (float)s_out_ms : 0.0f;
        brightness((int)lroundf(s_from * out));
        if (out <= 0.0f) {
            if (bsp_display_lock((uint32_t)-1) == ESP_OK) {
                lv_obj_set_hidden(s_moon, true);
                lv_obj_set_hidden(s_ring, true);
                lv_refr_now(NULL);   /* black in the panel's memory before LVGL stops */
                bsp_display_unlock();
            }
            s_phase = UI_DARK;
            go_dark();
        }
    }
}

bool sc_ui_busy(void)
{
    return s_phase != UI_DARK;
}

bool sc_ui_take_tap(void)
{
    return atomic_exchange(&s_tapped, false);
}
