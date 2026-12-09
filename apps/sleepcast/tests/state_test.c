/*
 * Host test for sleepcast's state machine (main/sc_state.c), under ASan and
 * UBSan: `tools/lab sleepcast test`.
 */
#include <stdio.h>

#include "sc_state.h"

static int s_fails;

#define CHECK(cond)                                                                    \
    do {                                                                               \
        if (!(cond)) {                                                                 \
            fprintf(stderr, "%s:%d: CHECK(%s) failed\n", __FILE__, __LINE__, #cond); \
            s_fails++;                                                                 \
        }                                                                              \
    } while (0)

static const sc_config_t CFG = { .tap_to_play = true, .glyph_ms = 5000, .fade_out_ms = 3000 };

/* Ticks every 50 ms from *t up to (not including) until; returns the OR of the actions. */
static unsigned run(sc_state_t *s, uint32_t *t, uint32_t until)
{
    unsigned act = 0;
    for (; (int32_t)(until - *t) > 0; *t += 50) {
        act |= sc_state_step(s, SC_EV_TICK, *t);
    }
    return act;
}

static void play_then_stop(void)
{
    sc_state_t s;
    uint32_t t = 1000;
    sc_state_init(&s, &CFG, t);
    CHECK(s.mode == SC_IDLE);

    CHECK(sc_state_step(&s, SC_EV_STOP, t) == 0 && s.mode == SC_IDLE);   /* stop when idle: nothing */
    unsigned a = sc_state_step(&s, SC_EV_PLAY, t);
    CHECK(a == (SC_ACT_GLYPH_ON | SC_ACT_NEXT_STORY | SC_ACT_PLAY));
    CHECK(s.mode == SC_WAKE && s.glyph && s.glyph_count == 1);

    CHECK(sc_state_step(&s, SC_EV_STARTED, t += 300) == 0);
    CHECK(s.mode == SC_PLAYING);

    /* While the story plays, the glyph stays, long past glyph_ms. */
    a = run(&s, &t, 1000 + 60000);
    CHECK(a == 0 && s.glyph && s.mode == SC_PLAYING);

    /* Play again while playing: only the moon; the story goes on. */
    a = sc_state_step(&s, SC_EV_PLAY, t);
    CHECK(a == SC_ACT_GLYPH_ON && s.mode == SC_PLAYING && s.glyph_count == 2);

    /* Stop: the audio fades out and the moon dims with it, though its minute
     * isn't over; then stop, and nothing more: the board can sleep. */
    a = sc_state_step(&s, SC_EV_STOP, t += 1000);
    CHECK(a == (SC_ACT_FADE_OUT | SC_ACT_DIM_OUT) && s.mode == SC_FADE_OUT && !s.glyph);
    uint32_t stopped = t;
    a = run(&s, &t, stopped + 2950);
    CHECK(a == 0 && s.mode == SC_FADE_OUT);
    a = run(&s, &t, stopped + 3100);
    CHECK(a == SC_ACT_STOP && s.mode == SC_IDLE);
    CHECK(run(&s, &t, stopped + 60000) == 0);   /* no panel off later: it's already dark */
    CHECK(sc_state_step(&s, SC_EV_STOP, t) == 0);   /* stop again: nothing */

    /* The moon alone (a tap, no story): stop dims it too. */
    sc_config_t no_tap = CFG;
    no_tap.tap_to_play = false;
    sc_state_init(&s, &no_tap, t);
    CHECK(sc_state_step(&s, SC_EV_TAP, t) == SC_ACT_GLYPH_ON);
    CHECK(sc_state_step(&s, SC_EV_STOP, t += 1000) == SC_ACT_DIM_OUT && !s.glyph && s.mode == SC_IDLE);
    CHECK(run(&s, &t, t + 60000) == 0);
}

static void story_ends_by_itself(void)
{
    sc_state_t s;
    uint32_t t = 0;
    sc_state_init(&s, &CFG, t);
    sc_state_step(&s, SC_EV_PLAY, t);
    sc_state_step(&s, SC_EV_STARTED, t += 100);
    run(&s, &t, 600000);   /* ten minutes of story */

    unsigned a = sc_state_step(&s, SC_EV_STORY_END, t);
    CHECK(a == SC_ACT_FADE_OUT && s.mode == SC_FADE_OUT);
    /* The glyph glowed the whole story; it goes with the stop, its minute long over. */
    CHECK(s.glyph);
    a = run(&s, &t, t + 3100);
    CHECK(a == (SC_ACT_STOP | SC_ACT_PANEL_OFF) && s.mode == SC_IDLE && !s.glyph);
    /* Exactly one story: nothing starts again. */
    CHECK(run(&s, &t, t + 60000) == 0 && s.mode == SC_IDLE);
}

static void taps(void)
{
    sc_state_t s;
    uint32_t t = 0;

    /* A tap starts a story when idle, with tap_to_play... */
    sc_state_init(&s, &CFG, t);
    CHECK(sc_state_step(&s, SC_EV_TAP, t) == (SC_ACT_GLYPH_ON | SC_ACT_NEXT_STORY | SC_ACT_PLAY));
    sc_state_step(&s, SC_EV_STARTED, t += 100);
    /* ...but never stops one: it brings the moon back. */
    CHECK(sc_state_step(&s, SC_EV_TAP, t += 100) == SC_ACT_GLYPH_ON && s.mode == SC_PLAYING);

    /* Without tap_to_play, a tap only shows the moon. */
    sc_config_t no_tap = CFG;
    no_tap.tap_to_play = false;
    sc_state_init(&s, &no_tap, t);
    CHECK(sc_state_step(&s, SC_EV_TAP, t) == SC_ACT_GLYPH_ON && s.mode == SC_IDLE);
    /* With no story, the moon glows glyph_ms, then goes. */
    uint32_t tapped = t;
    CHECK(run(&s, &t, tapped + 4950) == 0 && s.glyph);
    CHECK(run(&s, &t, tapped + 5100) == SC_ACT_PANEL_OFF && !s.glyph);
    t = tapped;
    CHECK(sc_state_step(&s, SC_EV_PLAY, t += 10) == (SC_ACT_GLYPH_ON | SC_ACT_NEXT_STORY | SC_ACT_PLAY));
}

static void buttons_while_starting_and_stopping(void)
{
    sc_state_t s;
    uint32_t t = 0;
    sc_state_init(&s, &CFG, t);

    /* Play again before the player started: the moon; still starting. */
    sc_state_step(&s, SC_EV_PLAY, t);
    CHECK(sc_state_step(&s, SC_EV_PLAY, t += 100) == SC_ACT_GLYPH_ON && s.mode == SC_WAKE);
    /* Stop before the player started: stop, the moon dimming. */
    CHECK(sc_state_step(&s, SC_EV_STOP, t += 100) == (SC_ACT_FADE_OUT | SC_ACT_DIM_OUT));
    CHECK(s.mode == SC_FADE_OUT);

    /* While fading out: play brings the moon back, stop dims it again, and
     * stop once more does nothing; it stops all the same. */
    CHECK(sc_state_step(&s, SC_EV_PLAY, t += 1000) == SC_ACT_GLYPH_ON);
    CHECK(sc_state_step(&s, SC_EV_STOP, t += 10) == SC_ACT_DIM_OUT);
    CHECK(sc_state_step(&s, SC_EV_STOP, t += 10) == 0);
    CHECK(s.mode == SC_FADE_OUT);
    run(&s, &t, 200 + 3100);
    CHECK(s.mode == SC_IDLE);

    /* A story shorter than its fade, ending before it started. */
    sc_state_step(&s, SC_EV_PLAY, t += 10000);
    CHECK(sc_state_step(&s, SC_EV_STORY_END, t += 10) == SC_ACT_FADE_OUT && s.mode == SC_FADE_OUT);
}

static void errors(void)
{
    sc_state_t s;
    uint32_t t = 0;
    const sc_event_t lead_in[][2] = {
        { SC_EV_PLAY, SC_EV_TICK },      /* WAKE */
        { SC_EV_PLAY, SC_EV_STARTED },   /* PLAYING */
    };
    for (unsigned i = 0; i < 2; i++) {
        sc_state_init(&s, &CFG, t);
        sc_state_step(&s, lead_in[i][0], t);
        sc_state_step(&s, lead_in[i][1], t += 10);
        CHECK(sc_state_step(&s, SC_EV_ERROR, t += 10) & SC_ACT_STOP);
        CHECK(s.mode == SC_IDLE);
        CHECK(!(run(&s, &t, t + 60000) & (SC_ACT_PLAY | SC_ACT_NEXT_STORY)));   /* no retry */
    }

    /* While fading out. */
    sc_state_init(&s, &CFG, t);
    sc_state_step(&s, SC_EV_PLAY, t);
    sc_state_step(&s, SC_EV_STARTED, t += 10);
    sc_state_step(&s, SC_EV_STOP, t += 10);
    CHECK(sc_state_step(&s, SC_EV_ERROR, t += 10) & SC_ACT_STOP);
    CHECK(s.mode == SC_IDLE);

    /* An error long into a story: stop, and the moon goes with it. */
    sc_state_step(&s, SC_EV_PLAY, t += 10);
    sc_state_step(&s, SC_EV_STARTED, t += 10);
    run(&s, &t, t + 60000);
    CHECK(sc_state_step(&s, SC_EV_ERROR, t) == (SC_ACT_STOP | SC_ACT_PANEL_OFF) && !s.glyph);

    /* When idle: nothing to stop. */
    CHECK(sc_state_step(&s, SC_EV_ERROR, t += 10) == 0);
}

static void stray_player_events(void)
{
    sc_state_t s;
    sc_state_init(&s, &CFG, 0);
    CHECK(sc_state_step(&s, SC_EV_STARTED, 10) == SC_ACT_STOP && s.mode == SC_IDLE);
    CHECK(sc_state_step(&s, SC_EV_STORY_END, 20) == SC_ACT_STOP && s.mode == SC_IDLE);
}

static void clock_wraps(void)
{
    sc_state_t s;
    uint32_t t = 0xFFFFF000u;   /* 4 s before the 32-bit millisecond clock wraps */
    sc_state_init(&s, &CFG, t);
    sc_state_step(&s, SC_EV_PLAY, t);
    sc_state_step(&s, SC_EV_STARTED, t += 100);
    unsigned a = run(&s, &t, 0xFFFFF000u + 5100);   /* past the wrap: still playing, still glowing */
    CHECK(a == 0 && s.glyph);
    CHECK(sc_state_step(&s, SC_EV_STOP, t) == (SC_ACT_FADE_OUT | SC_ACT_DIM_OUT));
    uint32_t stopped = t;
    a = run(&s, &t, stopped + 3100);
    CHECK(a == SC_ACT_STOP && s.mode == SC_IDLE);
}

static void names(void)
{
    CHECK(sc_mode_name(SC_FADE_OUT)[0] == 'f');
    CHECK(sc_mode_name((sc_mode_t)99)[0] == '?');
    CHECK(sc_event_name(SC_EV_TICK)[0] == 't');
    CHECK(sc_event_name(SC_EV_STOP)[1] == 't');
    CHECK(sc_event_name((sc_event_t)99)[0] == '?');
}

int main(void)
{
    play_then_stop();
    story_ends_by_itself();
    taps();
    buttons_while_starting_and_stopping();
    errors();
    stray_player_events();
    clock_wraps();
    names();
    if (s_fails) {
        fprintf(stderr, "%d check(s) failed\n", s_fails);
        return 1;
    }
    puts("state_test: ok");
    return 0;
}
