/*
 * sleepcast's power management. The CPU never runs above CONFIG_SC_CPU_MAX_MHZ
 * (80): ESP-IDF raises it to the maximum whenever a task runs, so the maximum
 * is what work runs at. 80 MHz is also the floor while a story plays: the I2S
 * driver holds APB_FREQ_MAX while audio runs, and on the ESP32-S3 that needs
 * the CPU at 80 MHz. Between bits of work it drops to CONFIG_SC_CPU_MIN_MHZ
 * (20), and light-sleeps when idle and dark. The buttons and the screen wake
 * it (sc_board, sc_ui).
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>

#include "esp_err.h"

/* Frequency scaling and automatic light sleep, and the GPIO wake source. */
esp_err_t sc_power_init(void);

typedef enum {
    SC_POWER_IDLE,    /* free to drop to the minimum and light-sleep */
    SC_POWER_AUDIO,   /* 80 MHz, no light sleep: a story, from asking for it to its end */
} sc_power_t;

/* Hold the CPU at least at this level until it's set again. */
void sc_power_level(sc_power_t level);

/* USB power on or off: on, the board stays out of light sleep, so a computer
 * can see it (its USB doesn't answer from light sleep). */
void sc_power_usb(bool present);

/* A computer is plugged in but hasn't taken the port (no SOF): its first try
 * came while the board slept. Detach and attach again (the D+ pull-up off for
 * a moment), so it enumerates afresh. */
void sc_power_usb_reattach(void);

/* A line for the console's >pm: the clock now, and the time spent in each
 * power mode since boot (CONFIG_PM_PROFILING), printed to stdout. */
void sc_power_report(char *line, size_t len);
