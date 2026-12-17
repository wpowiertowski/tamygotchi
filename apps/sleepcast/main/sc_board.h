/*
 * sleepcast's board glue for the Waveshare 1.75C: the two side buttons and the
 * PMU's codec rail. (The amp is the codec's: sc_player.) The first candidate
 * for a shared components/lab_board once a second app needs it.
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>

#include "esp_err.h"

typedef enum {
    SC_BTN_NONE = 0,
    SC_BTN_BOOT,   /* bottom, GPIO 0, active low: play (a story when idle, else the moon) */
    SC_BTN_PWR,    /* top, GPIO 3 high while held: stop; also the PMU's power key (off held 10 s) */
} sc_button_t;

/* I2C, the PMU (only the ESP32's and the codecs' outputs on: lab_pmu), the
 * mics off, the button GPIOs. */
esp_err_t sc_board_init(void);

/* A line about power for the console's >power: the chip's temperature, USB
 * and battery, the charger, the rails (the AXP2101's registers, raw too). */
void sc_board_power(char *line, size_t len);

/* Call every 10 ms while awake. Returns a button just pressed (debounced,
 * 30 ms), or SC_BTN_NONE. A button already held at boot counts only once
 * released. */
sc_button_t sc_board_poll_buttons(void);

/* The battery, 0 to 100 % (the PMU's fuel gauge), or -1 if the PMU doesn't answer. */
int sc_board_battery_pct(void);

/* USB power present (the PMU's VBUS good). false if the PMU doesn't answer. */
bool sc_board_vbus(void);

/* Both buttons released (debounced): the board may sleep. */
bool sc_board_buttons_up(void);

/* Before sleeping: a press (BOOT low, PWR high) then fires on_wake once, from
 * the GPIO interrupt, and wakes the chip from light sleep. Set on_wake first. */
void sc_board_set_wake(void (*on_wake)(void));
void sc_board_arm_wake(void);
