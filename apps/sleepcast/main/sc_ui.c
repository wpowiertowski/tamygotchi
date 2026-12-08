/* sleepcast's screen (sc_ui.h). */
#include "sc_ui.h"

#include <stdatomic.h>

#include "bsp/esp-bsp.h"
#include "driver/gpio.h"
#include "esp_attr.h"
#include "esp_check.h"
#include "esp_log.h"
#include "esp_lv_adapter.h"
#include "esp_lv_adapter_input.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lvgl.h"

static const char *TAG = "sc_ui";

/* Dim and warm: amber at a low panel brightness. Tuned by eye in S1/S5. */
#define GLYPH_RGB 0x7a3d00
#define GLYPH_BRIGHTNESS 20   /* percent */
#define MOON_D 40             /* the crescent's disc, in pixels */
#define DRIFT 16              /* how far it wanders from the centre, each way */
#define RENDER_MS 60          /* one LVGL refresh, so the new frame is drawn before the panel lights */

static lv_obj_t *s_moon, *s_shadow;
static atomic_bool s_tapped;
static atomic_bool s_dark;
static bool s_paused;
static void (*s_on_wake)(void);

/* LVGL's click: a tap while the glyph shows. */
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

static lv_obj_t *disc(lv_obj_t *parent, uint32_t rgb)
{
    lv_obj_t *o = lv_obj_create(parent);
    lv_obj_remove_style_all(o);
    lv_obj_set_size(o, MOON_D, MOON_D);
    lv_obj_set_style_radius(o, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(o, lv_color_hex(rgb), 0);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    lv_obj_set_clickable(o, false);   /* taps go to the screen */
    lv_obj_set_hidden(o, true);
    return o;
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

esp_err_t sc_ui_init(void)
{
    lv_display_t *display = bsp_display_start();
    ESP_RETURN_ON_FALSE(display, ESP_FAIL, TAG, "the display didn't start");
    bsp_display_brightness_set(0);
    ESP_RETURN_ON_FALSE(bsp_display_lock((uint32_t)-1) == ESP_OK, ESP_FAIL, TAG, "display lock");
    lv_obj_t *screen = lv_screen_active();
    lv_obj_set_style_bg_color(screen, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, 0);
    lv_obj_add_event_cb(screen, on_click, LV_EVENT_CLICKED, NULL);
    /* A crescent: an amber disc with a black one over its upper right. */
    s_moon = disc(screen, GLYPH_RGB);
    s_shadow = disc(screen, 0x000000);
    bsp_display_unlock();

    const esp_lv_adapter_touch_callbacks_t cbs = { .on_interrupt = on_touch_irq };
    if (esp_lv_adapter_set_touch_callbacks(bsp_display_get_input_dev(), &cbs) != ESP_OK) {
        ESP_LOGW(TAG, "no touch callback: a tap won't wake the dark screen");
    }
    vTaskDelay(pdMS_TO_TICKS(RENDER_MS));   /* the black screen drawn */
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
    int dx = (int)((count * 7u) % (2 * DRIFT + 1)) - DRIFT;
    int dy = (int)((count * 11u) % (2 * DRIFT + 1)) - DRIFT;
    wake();
    if (bsp_display_lock((uint32_t)-1) != ESP_OK) {
        return;
    }
    lv_obj_align(s_moon, LV_ALIGN_CENTER, dx, dy);
    lv_obj_align(s_shadow, LV_ALIGN_CENTER, dx + MOON_D / 3, dy - MOON_D / 4);
    lv_obj_set_hidden(s_moon, false);
    lv_obj_set_hidden(s_shadow, false);
    bsp_display_unlock();
    vTaskDelay(pdMS_TO_TICKS(RENDER_MS));   /* drawn before it's lit: no flash of the last frame */
    bsp_display_brightness_set(GLYPH_BRIGHTNESS);
}

void sc_ui_off(void)
{
    bsp_display_brightness_set(0);
    if (bsp_display_lock((uint32_t)-1) == ESP_OK) {
        lv_obj_set_hidden(s_moon, true);
        lv_obj_set_hidden(s_shadow, true);
        bsp_display_unlock();
    }
    vTaskDelay(pdMS_TO_TICKS(RENDER_MS));   /* hidden in the panel's memory too */
    go_dark();
}

bool sc_ui_take_tap(void)
{
    return atomic_exchange(&s_tapped, false);
}
