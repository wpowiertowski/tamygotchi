/*
 * sleepcast's audio out: ES8311 → amp → speaker at 24 kHz mono, on a task of
 * its own. S1: a test tone generated in code; S4 adds stories (file →
 * decoder → gain and fade → codec).
 */
#pragma once

#include <stdint.h>

#include "esp_err.h"
#include "sc_state.h"

/* Called on the player's task with SC_EV_STARTED, SC_EV_STORY_END or SC_EV_ERROR. */
typedef void (*sc_player_event_fn)(sc_event_t ev);

/* The codec and I2S at 24 kHz, closed (amp off) until something plays. */
esp_err_t sc_player_init(sc_player_event_fn on_event);

/* S1: a sine of hz for ms, at the volume ceiling, ramped in and out. */
void sc_player_play_tone(uint32_t hz, uint32_t ms);

/* Fade what's playing out over ms; silence follows until sc_player_stop(). */
void sc_player_fade_out(uint32_t ms);

/* Silence (a short ramp if anything plays), then the codec closed, amp off. */
void sc_player_stop(void);
