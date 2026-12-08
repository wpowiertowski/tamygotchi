/*
 * sleepcast's board glue for the Waveshare 1.75C: the two side buttons and the
 * PMU's codec rail. (The amp is the codec's: sc_player.) The first candidate
 * for a shared components/lab_board once a second app needs it.
 */
#pragma once

#include <stdbool.h>

#include "esp_err.h"

typedef enum {
    SC_BTN_NONE = 0,
    SC_BTN_BOOT,   /* bottom, GPIO 0, active low: play and stop */
    SC_BTN_PWR,    /* top, GPIO 3 high while held; also the PMU's power key */
} sc_button_t;

/* I2C, the PMU check (ALDO1 on for the codecs), the button GPIOs. */
esp_err_t sc_board_init(void);

/* Call every 10 ms. Returns a button just pressed (debounced, 30 ms), or
 * SC_BTN_NONE. A button already held at boot counts only once released. */
sc_button_t sc_board_poll_buttons(void);
