/*
 * sleepcast's screen (R5): black, and after a press one dim warm glyph, a
 * crescent moon, for a few seconds; otherwise the panel dark. No white or
 * blue anywhere.
 *
 * Dark also means idle for power: LVGL's task and tick stop, and the touch
 * line wakes the board from light sleep (sc_power). A touch while dark comes
 * through sc_ui_take_tap() and the wake callback.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "esp_err.h"

/* The display, black and dark. */
esp_err_t sc_ui_init(void);

/* Called from the touch interrupt when a touch arrives while dark. */
void sc_ui_set_wake(void (*on_wake)(void));

/* The glyph on, a few pixels from the last one (count: sc_state's glyph_count). */
void sc_ui_glyph(uint32_t count);

/* The glyph gone, the panel dark, LVGL paused. */
void sc_ui_off(void);

/* A tap on the screen since the last call. */
bool sc_ui_take_tap(void);
