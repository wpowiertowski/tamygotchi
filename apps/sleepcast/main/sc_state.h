/*
 * sleepcast's state machine: plain C, no ESP-IDF headers, so it runs on the
 * host under the sanitizers (tests/state_test.c).
 *
 *   IDLE ──play/tap──► WAKE (glyph on, pick a story, play) ──started──► PLAYING
 *   WAKE, PLAYING ──stop──► FADE_OUT (fade_out_ms, the moon dimming too) ──► IDLE (stopped, dark)
 *   PLAYING ──story ending──► FADE_OUT ──► IDLE
 *   any ──error──► IDLE (stopped; nothing restarts on its own)
 *
 * Play (BOOT, or a tap with tap_to_play) starts a story only when idle;
 * otherwise it brings the moon back. Stop (PWR) only stops: the audio and the
 * moon fade out together, and the board can sleep. The caller feeds
 * it events with the time and carries out the actions it returns: it never
 * touches hardware itself. The glyph comes on with every play or tap and stays
 * while a story plays (until IDLE) and for glyph_ms after the last play or
 * tap, whichever is later; then it goes off, and the panel with it.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    SC_IDLE,       /* silent, dark */
    SC_WAKE,       /* a story was asked for; waiting for the player to start it */
    SC_PLAYING,
    SC_FADE_OUT,   /* stopping: fade_out_ms, then IDLE */
} sc_mode_t;

typedef enum {
    SC_EV_PLAY,        /* BOOT: start a story (idle), else the moon */
    SC_EV_STOP,        /* PWR: fade out what's playing */
    SC_EV_TAP,         /* a tap on the screen: as PLAY with tap_to_play, else only the moon */
    SC_EV_STARTED,     /* the player is playing the story */
    SC_EV_STORY_END,   /* the story has fade_out_ms or less left, or has ended */
    SC_EV_ERROR,       /* the player or the store failed */
    SC_EV_TICK,        /* time passes: call it often (every 50 ms or so) */
} sc_event_t;

/* What the caller does, as bits of sc_state_step()'s result, in this order. */
enum {
    SC_ACT_GLYPH_ON = 1u << 0,    /* panel on, the dim glyph shown (moved a little each time) */
    SC_ACT_NEXT_STORY = 1u << 1,  /* pick the story to play (at random, not the last one) */
    SC_ACT_PLAY = 1u << 2,        /* start that story, fading in */
    SC_ACT_FADE_OUT = 1u << 3,    /* fade the audio out over fade_out_ms */
    SC_ACT_STOP = 1u << 4,        /* stop the audio, amp off */
    SC_ACT_PANEL_OFF = 1u << 5,   /* glyph gone, panel off */
    SC_ACT_DIM_OUT = 1u << 6,     /* glyph gone, the moon dimming to dark over fade_out_ms (a stop) */
};

typedef struct {
    bool tap_to_play;       /* CONFIG_SC_TAP_TO_PLAY */
    uint32_t glyph_ms;      /* how long the glyph stays after a play or tap, at least */
    uint32_t fade_out_ms;   /* how long FADE_OUT lasts */
} sc_config_t;

typedef struct {
    sc_config_t cfg;
    sc_mode_t mode;
    uint32_t mode_ms;         /* when the current mode began */
    bool glyph;               /* the glyph is showing */
    uint32_t glyph_until_ms;  /* ...until then */
    uint32_t glyph_count;     /* glyphs shown so far: the UI moves each one against burn-in */
} sc_state_t;

void sc_state_init(sc_state_t *s, const sc_config_t *cfg, uint32_t now_ms);

/* One event at now_ms (a free-running millisecond clock; it may wrap).
 * Returns SC_ACT_* bits, 0 when nothing is to be done. */
unsigned sc_state_step(sc_state_t *s, sc_event_t ev, uint32_t now_ms);

const char *sc_mode_name(sc_mode_t mode);
const char *sc_event_name(sc_event_t ev);

#ifdef __cplusplus
}
#endif
