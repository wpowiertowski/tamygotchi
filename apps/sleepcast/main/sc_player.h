/*
 * sleepcast's audio out: ES8311 → amp → speaker at 24 kHz mono, on a task of
 * its own. A story: file → MP3 decoder → fades → codec (at the volume
 * ceiling). The test tone, generated in code, plays when there are no stories.
 */
#pragma once

#include <stdint.h>

#include "esp_err.h"
#include "sc_state.h"
#include "sc_store.h"

/* Called on the player's task with SC_EV_STARTED, SC_EV_STORY_END or SC_EV_ERROR. */
typedef void (*sc_player_event_fn)(sc_event_t ev);

/* The codec and I2S at 24 kHz, closed (amp off) until something plays. */
esp_err_t sc_player_init(sc_player_event_fn on_event);

/* A sine of hz for ms, at the volume ceiling, ramped in and out. */
void sc_player_play_tone(uint32_t hz, uint32_t ms);

/* The MP3 at path (24 kHz, from pack_stories.py), ms long, faded in over
 * CONFIG_SC_FADE_IN_MS. SC_EV_STORY_END comes CONFIG_SC_FADE_OUT_MS before
 * its end; then fade it out. */
void sc_player_play_story(const char *path, uint32_t ms);

/* Fade what's playing out over ms; silence follows until sc_player_stop(). */
void sc_player_fade_out(uint32_t ms);

/* Silence (a short ramp if anything plays), then the codec closed, amp off. */
void sc_player_stop(void);
