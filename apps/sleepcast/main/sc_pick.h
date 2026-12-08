/*
 * sleepcast's story order: a shuffle bag. Plain C, no ESP-IDF headers, so it
 * runs on the host under the sanitizers (tests/pick_test.c).
 *
 * Each round plays every story once, in a random order; then a new round
 * starts, never with the story that ended the last one (with more than one
 * story). The bag is two numbers, so sc_store keeps it in NVS and a power cut
 * doesn't start the round again.
 */
#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SC_BAG_MAX 32   /* stories a bag holds: one bit each */

typedef struct {
    uint32_t played;   /* bit i: story i played this round */
    int32_t last;      /* the story picked last, or -1 */
} sc_bag_t;

/* An empty bag: a round not started, nothing played. */
void sc_bag_init(sc_bag_t *b);

/* The next story of count (1 to SC_BAG_MAX), marked played; -1 if count is
 * out of range. rnd returns uniformly random 32-bit numbers. A bag from
 * storage that doesn't fit count (bits past it, last past it) is mended. */
int sc_bag_pick(sc_bag_t *b, int count, uint32_t (*rnd)(void));

/* How many of count played this round. */
int sc_bag_played(const sc_bag_t *b, int count);

#ifdef __cplusplus
}
#endif
