/*
 * sleepcast's screen (R5): black; after a press the moon (sc_moon), pixel art
 * filling the round screen, glowing slowly in dim amber for a few seconds;
 * otherwise the panel dark. No white or blue anywhere.
 *
 * The moon is drawn once; the glow is the panel's brightness, so it costs no
 * rendering. Dark also means idle for power: LVGL's task and tick stop, the
 * panel sleeps (SLPIN), and the touch line wakes the board from light sleep
 * (sc_power). A touch while dark comes
 * through sc_ui_take_tap() and the wake callback.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "esp_err.h"

/* The display, black and dark; the moon drawn, hidden. */
esp_err_t sc_ui_init(void);

/* Called from the touch interrupt when a touch arrives while dark. */
void sc_ui_set_wake(void (*on_wake)(void));

/* The moon on, fading in, a few pixels from the last time (count: sc_state's glyph_count). */
void sc_ui_glyph(uint32_t count);

/* The moon fades out over fade_ms; then the panel is dark and LVGL paused. */
void sc_ui_off(uint32_t fade_ms);

/* The battery ring (sc_ring.h): segments 0 to 10 shows it, -1 hides it. It
 * glows and fades with the moon; set it before sc_ui_glyph() to have it in
 * the moon's first frame. */
void sc_ui_ring(int segments);

/* Call every loop while awake: the glow and the fades. */
void sc_ui_tick(uint32_t now_ms);

/* A fade or the moon still on: don't sleep yet. */
bool sc_ui_busy(void);

/* A tap on the screen since the last call. */
bool sc_ui_take_tap(void);
