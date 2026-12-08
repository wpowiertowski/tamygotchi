/*
 * sleepcast's screen (R5): black, and after a press one dim warm glyph, a
 * crescent moon, for a few seconds; otherwise the panel at brightness 0.
 * No white or blue anywhere.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "esp_err.h"

/* The display, black and dark. */
esp_err_t sc_ui_init(void);

/* The glyph on, a few pixels from the last one (count: sc_state's glyph_count). */
void sc_ui_glyph(uint32_t count);

/* The glyph gone, the panel dark. */
void sc_ui_off(void);

/* A tap on the screen since the last call (LVGL reports it on its task). */
bool sc_ui_take_tap(void);
