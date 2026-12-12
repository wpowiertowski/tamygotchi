/* sleepcast's power management (sc_power.h). */
#include "sc_power.h"

#include <stdio.h>

#include "esp_check.h"
#include "esp_log.h"
#include "esp_pm.h"
#include "esp_private/esp_clk.h"
#include "esp_sleep.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "hal/usb_serial_jtag_ll.h"
#include "sdkconfig.h"

static const char *TAG = "sc_power";

static esp_pm_lock_handle_t s_audio;   /* APB_FREQ_MAX: 80 MHz on the S3, no light sleep */
static esp_pm_lock_handle_t s_usb;     /* NO_LIGHT_SLEEP: USB power is there */
static bool s_usb_held;
static sc_power_t s_level = SC_POWER_IDLE;

esp_err_t sc_power_init(void)
{
    const esp_pm_config_t cfg = {
        .max_freq_mhz = CONFIG_SC_CPU_MAX_MHZ,
        .min_freq_mhz = CONFIG_SC_CPU_MIN_MHZ,
        .light_sleep_enable = true,
    };
    ESP_RETURN_ON_ERROR(esp_pm_configure(&cfg), TAG, "esp_pm_configure (%d-%d MHz)", CONFIG_SC_CPU_MIN_MHZ,
                        CONFIG_SC_CPU_MAX_MHZ);
    ESP_RETURN_ON_ERROR(esp_pm_lock_create(ESP_PM_APB_FREQ_MAX, 0, "sc_audio", &s_audio), TAG, "lock");
    ESP_RETURN_ON_ERROR(esp_pm_lock_create(ESP_PM_NO_LIGHT_SLEEP, 0, "sc_usb", &s_usb), TAG, "lock");
    /* The pins sc_board and sc_ui arm (gpio_wakeup_enable) wake it from light sleep. */
    ESP_RETURN_ON_ERROR(esp_sleep_enable_gpio_wakeup(), TAG, "GPIO wakeup");
    ESP_LOGI(TAG, "CPU %d MHz at most, %d between work; light sleep when idle (not while a computer is on USB)",
             CONFIG_SC_CPU_MAX_MHZ, CONFIG_SC_CPU_MIN_MHZ);
    return ESP_OK;
}

void sc_power_level(sc_power_t level)
{
    if (level == s_level || !s_audio) {
        return;
    }
    if (level == SC_POWER_AUDIO) {
        esp_pm_lock_acquire(s_audio);
    } else {
        esp_pm_lock_release(s_audio);
    }
    s_level = level;
}

void sc_power_usb(bool present)
{
    if (present == s_usb_held || !s_usb) {
        return;
    }
    s_usb_held = present;
    if (present) {
        esp_pm_lock_acquire(s_usb);
    } else {
        esp_pm_lock_release(s_usb);
    }
}

void sc_power_usb_reattach(void)
{
    const usb_serial_jtag_pull_override_vals_t detached = { 0 };   /* no pull-ups: as if unplugged */
    usb_serial_jtag_ll_phy_enable_pull_override(&detached);
    vTaskDelay(pdMS_TO_TICKS(200));
    usb_serial_jtag_ll_phy_disable_pull_override();   /* the port's own D+ pull-up: attached */
}

void sc_power_report(char *line, size_t len)
{
#if CONFIG_PM_PROFILING
    esp_pm_dump_locks(stdout);
#endif
    snprintf(line, len, "cpu %d MHz now; %s; min %d MHz", esp_clk_cpu_freq() / 1000000,
             s_level == SC_POWER_AUDIO ? "held at 80 MHz for audio" : "free to drop and sleep",
             CONFIG_SC_CPU_MIN_MHZ);
}
