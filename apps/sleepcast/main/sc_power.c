/* sleepcast's power management (sc_power.h). */
#include "sc_power.h"

#include <stdio.h>

#include "esp_check.h"
#include "esp_log.h"
#include "esp_pm.h"
#include "esp_private/esp_clk.h"
#include "esp_sleep.h"
#include "sdkconfig.h"

static const char *TAG = "sc_power";

#define CPU_MAX_MHZ 240

static esp_pm_lock_handle_t s_full;
static bool s_awake;

esp_err_t sc_power_init(void)
{
    const esp_pm_config_t cfg = {
        .max_freq_mhz = CPU_MAX_MHZ,
        .min_freq_mhz = CONFIG_SC_CPU_MIN_MHZ,
        .light_sleep_enable = true,
    };
    ESP_RETURN_ON_ERROR(esp_pm_configure(&cfg), TAG, "esp_pm_configure (%d-%d MHz)", CONFIG_SC_CPU_MIN_MHZ,
                        CPU_MAX_MHZ);
    ESP_RETURN_ON_ERROR(esp_pm_lock_create(ESP_PM_CPU_FREQ_MAX, 0, "sc_awake", &s_full), TAG, "lock");
    /* The pins sc_board and sc_ui arm (gpio_wakeup_enable) wake it from light sleep. */
    ESP_RETURN_ON_ERROR(esp_sleep_enable_gpio_wakeup(), TAG, "GPIO wakeup");
    ESP_LOGI(TAG, "CPU %d to %d MHz, light sleep when idle (not while a computer is on USB)",
             CONFIG_SC_CPU_MIN_MHZ, CPU_MAX_MHZ);
    return ESP_OK;
}

void sc_power_awake(bool awake)
{
    if (awake == s_awake || !s_full) {
        return;
    }
    s_awake = awake;
    if (awake) {
        esp_pm_lock_acquire(s_full);
    } else {
        esp_pm_lock_release(s_full);
    }
}

void sc_power_report(char *line, size_t len)
{
#if CONFIG_PM_PROFILING
    esp_pm_dump_locks(stdout);
#endif
    snprintf(line, len, "cpu %d MHz now; %s; min %d MHz", esp_clk_cpu_freq() / 1000000,
             s_awake ? "held at full speed" : "free to drop and sleep", CONFIG_SC_CPU_MIN_MHZ);
}
