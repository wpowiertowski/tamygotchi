/* sleepcast's screen (sc_ui.h). */
#include "sc_ui.h"

#include <math.h>
#include <stdatomic.h>

#include "bsp/esp-bsp.h"
#include "driver/gpio.h"
#include "esp_attr.h"
#include "esp_check.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_lv_adapter.h"
#include "esp_lv_adapter_input.h"
#include "esp_timer.h"
#include "lvgl.h"
#include "sc_moon.h"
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

static lv_obj_t *s_moon;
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

static void brightness(int pct)
{
    pct = pct < 0 ? 0 : pct > 100 ? 100 : pct;
    if (pct != s_level) {
        bsp_display_brightness_set(pct);
        s_level = pct;
    }
}

/* LVGL's click: a tap while the moon shows. */
static void on_click(lv_event_t *e)
{
    (void)e;
    atomic_store(&s_tapped, true);
}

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

/* Dark: LVGL stops (task and tick: light sleep can come), and the touch line
 * becomes a wake source. A touch on it fires on_touch_irq once. */
static void go_dark(void)
{
    if (atomic_load(&s_dark)) {
        return;
    }
    s_paused = esp_lv_adapter_pause(1000) == ESP_OK;
    if (!s_paused) {
        ESP_LOGW(TAG, "LVGL didn't pause");
    }
    atomic_store(&s_dark, true);
    gpio_wakeup_enable(BSP_LCD_TOUCH_INT, GPIO_INTR_LOW_LEVEL);
    gpio_intr_enable(BSP_LCD_TOUCH_INT);
}

/* And back: the touch line as the touch driver set it (falling edge), LVGL on. */
static void wake(void)
{
    if (!atomic_load(&s_dark)) {
        return;
    }
    atomic_store(&s_dark, false);
    gpio_wakeup_disable(BSP_LCD_TOUCH_INT);
    gpio_set_intr_type(BSP_LCD_TOUCH_INT, GPIO_INTR_NEGEDGE);
    gpio_intr_enable(BSP_LCD_TOUCH_INT);
    if (s_paused && esp_lv_adapter_resume() == ESP_OK) {
        s_paused = false;
    }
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

esp_err_t sc_ui_init(void)
{
    lv_display_t *display = bsp_display_start();
    ESP_RETURN_ON_FALSE(display, ESP_FAIL, TAG, "the display didn't start");
    brightness(0);
    ESP_RETURN_ON_FALSE(bsp_display_lock((uint32_t)-1) == ESP_OK, ESP_FAIL, TAG, "display lock");
    lv_obj_t *screen = lv_screen_active();
    lv_obj_set_style_bg_color(screen, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, 0);
    lv_obj_add_event_cb(screen, on_click, LV_EVENT_CLICKED, NULL);
    esp_err_t err = draw_moon(screen);
    lv_refr_now(NULL);   /* the black screen in the panel's memory */
    bsp_display_unlock();
    ESP_RETURN_ON_ERROR(err, TAG, "moon");

    const esp_lv_adapter_touch_callbacks_t cbs = { .on_interrupt = on_touch_irq };
    if (esp_lv_adapter_set_touch_callbacks(bsp_display_get_input_dev(), &cbs) != ESP_OK) {
        ESP_LOGW(TAG, "no touch callback: a tap won't wake the dark screen");
    }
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
