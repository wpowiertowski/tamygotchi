/*
 * sleepcast: a bedside story player for the Waveshare ESP32-S3-Touch-AMOLED-1.75C.
 * One press, one story, in the dark (DESIGN.md).
 *
 * S0 (scaffold): the display comes up black and the state machine is set up
 * from Kconfig. Buttons, the glyph and sound come in S1.
 */
#include "bsp/esp-bsp.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "lvgl.h"
#include "sc_state.h"

static const char *TAG = "sleepcast";

#if CONFIG_SC_TAP_TO_PLAY
#define SC_TAP_TO_PLAY true
#else
#define SC_TAP_TO_PLAY false
#endif

static sc_state_t s_state;

static uint32_t now_ms(void)
{
    return (uint32_t)(esp_timer_get_time() / 1000);
}

void app_main(void)
{
    /* R5: black, and nothing else until a press. */
    lv_display_t *display = bsp_display_start();
    if (!display) {
        ESP_LOGE(TAG, "the display didn't start");
        return;
    }
    if (bsp_display_lock((uint32_t)-1) != ESP_OK) {
        ESP_LOGE(TAG, "couldn't take the display lock");
        return;
    }
    lv_obj_t *screen = lv_screen_active();
    lv_obj_set_style_bg_color(screen, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, 0);
    bsp_display_unlock();

    const sc_config_t cfg = {
        .tap_to_play = SC_TAP_TO_PLAY,
        .glyph_ms = CONFIG_SC_GLYPH_MS,
        .fade_out_ms = CONFIG_SC_FADE_OUT_MS,
    };
    sc_state_init(&s_state, &cfg, now_ms());
    ESP_LOGI(TAG, "up: %s; tap to play %s, ceiling %d%%, fades %d/%d ms",
             sc_mode_name(s_state.mode), cfg.tap_to_play ? "on" : "off", CONFIG_SC_VOLUME_CEILING,
             CONFIG_SC_FADE_IN_MS, CONFIG_SC_FADE_OUT_MS);
}
