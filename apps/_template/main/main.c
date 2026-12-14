/*
 * The smallest lab app for the Waveshare ESP32-S3-Touch-AMOLED-1.75C: the
 * BSP's display, a black screen with the app's name in dim grey, one log
 * line, and only the power outputs it needs on. `tools/lab new <name>` copies
 * it; start from here.
 */
#include "bsp/esp-bsp.h"
#include "esp_log.h"
#include "lab_pmu.h"
#include "lvgl.h"

#define APP_NAME "_template"

static const char *TAG = APP_NAME;

void app_main(void)
{
    /* The PMU powers up with every output on, and the BSP leaves it so: keep
     * only the ESP32's and the codecs' (components/lab_pmu says why the
     * codecs', audio or not). Not fatal: they only cost battery. */
    if (bsp_i2c_init() != ESP_OK || lab_pmu_keep_rails(bsp_i2c_get_handle(), LAB_RAIL_ALDO1) != ESP_OK) {
        ESP_LOGW(TAG, "unused power outputs may still be on");
    }

    /* The BSP brings up the CO5300 panel (QSPI), touch and LVGL, with its
     * task and buffers. */
    lv_display_t *display = bsp_display_start();
    if (!display) {
        ESP_LOGE(TAG, "the display didn't start");
        return;
    }

    /* LVGL isn't thread safe: hold the BSP's lock around every lv_ call
     * ((uint32_t)-1 waits for it, ESP_OK means taken). */
    if (bsp_display_lock((uint32_t)-1) != ESP_OK) {
        ESP_LOGE(TAG, "couldn't take the display lock");
        return;
    }
    lv_obj_t *screen = lv_screen_active();
    lv_obj_set_style_bg_color(screen, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, 0);
    lv_obj_t *label = lv_label_create(screen);
    lv_label_set_text(label, APP_NAME);
    /* Dim: an AMOLED keeps static bright content (burn-in, KNOWLEDGE_BASE §7). */
    lv_obj_set_style_text_color(label, lv_color_hex(0x505050), 0);
    lv_obj_center(label);
    bsp_display_unlock();

    ESP_LOGI(TAG, "%s up", APP_NAME);
}
