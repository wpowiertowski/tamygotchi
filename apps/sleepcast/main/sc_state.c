/* sleepcast's state machine (sc_state.h). No ESP-IDF headers: host-tested. */
#include "sc_state.h"

#include <stddef.h>

/* a is at or after b on a clock that wraps. */
static bool reached(uint32_t a, uint32_t b)
{
    return (int32_t)(a - b) >= 0;
}

static void enter(sc_state_t *s, sc_mode_t mode, uint32_t now_ms)
{
    s->mode = mode;
    s->mode_ms = now_ms;
}

/* Every press shows the glyph again, for glyph_ms. */
static unsigned glyph_on(sc_state_t *s, uint32_t now_ms)
{
    s->glyph = true;
    s->glyph_until_ms = now_ms + s->cfg.glyph_ms;
    s->glyph_count++;
    return SC_ACT_GLYPH_ON;
}

void sc_state_init(sc_state_t *s, const sc_config_t *cfg, uint32_t now_ms)
{
    *s = (sc_state_t){ .cfg = *cfg };
    enter(s, SC_IDLE, now_ms);
}

unsigned sc_state_step(sc_state_t *s, sc_event_t ev, uint32_t now_ms)
{
    unsigned act = 0;

    if (ev == SC_EV_ERROR) {
        /* Back to silence, whatever was going on; nothing restarts by itself. */
        if (s->mode != SC_IDLE) {
            act |= SC_ACT_STOP;
            enter(s, SC_IDLE, now_ms);
        }
    }

    switch (s->mode) {
    case SC_IDLE:
        if (ev == SC_EV_PRESS || (ev == SC_EV_TAP && s->cfg.tap_to_play)) {
            act |= glyph_on(s, now_ms) | SC_ACT_NEXT_STORY | SC_ACT_PLAY;
            enter(s, SC_WAKE, now_ms);
        } else if (ev == SC_EV_STARTED || ev == SC_EV_STORY_END) {
            act |= SC_ACT_STOP;   /* audio with nothing asked for: silence it */
        }
        break;
    case SC_WAKE:
        if (ev == SC_EV_STARTED) {
            enter(s, SC_PLAYING, now_ms);
        } else if (ev == SC_EV_PRESS) {
            act |= glyph_on(s, now_ms) | SC_ACT_FADE_OUT;   /* changed her mind */
            enter(s, SC_FADE_OUT, now_ms);
        } else if (ev == SC_EV_STORY_END) {
            act |= SC_ACT_FADE_OUT;   /* a story shorter than its fade */
            enter(s, SC_FADE_OUT, now_ms);
        }
        break;
    case SC_PLAYING:
        if (ev == SC_EV_PRESS) {
            act |= glyph_on(s, now_ms) | SC_ACT_FADE_OUT;
            enter(s, SC_FADE_OUT, now_ms);
        } else if (ev == SC_EV_STORY_END) {
            act |= SC_ACT_FADE_OUT;
            enter(s, SC_FADE_OUT, now_ms);
        }
        break;
    case SC_FADE_OUT:
        if (ev == SC_EV_PRESS) {
            act |= glyph_on(s, now_ms);   /* seen, and already stopping */
        } else if (ev == SC_EV_TICK && reached(now_ms, s->mode_ms + s->cfg.fade_out_ms)) {
            act |= SC_ACT_STOP;
            enter(s, SC_IDLE, now_ms);
        }
        break;
    }

    if (s->glyph && reached(now_ms, s->glyph_until_ms) && !(act & SC_ACT_GLYPH_ON)) {
        s->glyph = false;
        act |= SC_ACT_PANEL_OFF;
    }
    return act;
}

const char *sc_mode_name(sc_mode_t mode)
{
    static const char *const NAMES[] = { "idle", "wake", "playing", "fade_out" };
    return (unsigned)mode < sizeof(NAMES) / sizeof(NAMES[0]) ? NAMES[mode] : "?";
}

const char *sc_event_name(sc_event_t ev)
{
    static const char *const NAMES[] = { "press", "tap", "started", "story_end", "error", "tick" };
    return (unsigned)ev < sizeof(NAMES) / sizeof(NAMES[0]) ? NAMES[ev] : "?";
}
