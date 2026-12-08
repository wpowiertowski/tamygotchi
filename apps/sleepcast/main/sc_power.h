/*
 * sleepcast's power management: the CPU at full speed only while something
 * happens (the glyph shows, audio plays), otherwise CONFIG_SC_CPU_MIN_MHZ and
 * light sleep; the buttons and the screen wake it (sc_board, sc_ui).
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>

#include "esp_err.h"

/* Frequency scaling and automatic light sleep, and the GPIO wake source. */
esp_err_t sc_power_init(void);

/* true: hold the CPU at full speed; false: let it drop and sleep. */
void sc_power_awake(bool awake);

/* A line for the console's >pm: the clock now, and the time spent in each
 * power mode since boot (CONFIG_PM_PROFILING), printed to stdout. */
void sc_power_report(char *line, size_t len);
