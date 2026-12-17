/*
 * The battery ring shown while a story plays (owner, 2026-12-17): a yellow
 * arc round the edge of the screen, 36 degrees for every 10 % of battery.
 * Plain C, so it runs on the host (tests/ring_test.c); sc_ui draws it.
 */
#pragma once

#ifdef __cplusplus
extern "C" {
#endif

#define SC_RING_SEGMENTS 10        /* 36 degrees each */
#define SC_RING_COLOUR 0xF0B400    /* warm yellow: no blue (R5); dim with the moon's brightness */

/* The segments to show for a battery percentage: rounded up, so a nearly
 * empty battery still shows one, and only 0 % shows none. */
static inline int sc_ring_segments(int pct)
{
    if (pct <= 0) {
        return 0;
    }
    if (pct >= 100) {
        return SC_RING_SEGMENTS;
    }
    return (pct * SC_RING_SEGMENTS + 99) / 100;
}

#ifdef __cplusplus
}
#endif
