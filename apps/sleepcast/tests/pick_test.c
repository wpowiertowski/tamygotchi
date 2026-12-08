/*
 * Host test for sleepcast's story order (main/sc_pick.c), under ASan and
 * UBSan: `tools/lab sleepcast test`.
 */
#include <stdio.h>
#include <string.h>

#include "sc_pick.h"

static int s_fails;

#define CHECK(cond)                                                                    \
    do {                                                                               \
        if (!(cond)) {                                                                 \
            fprintf(stderr, "%s:%d: CHECK(%s) failed\n", __FILE__, __LINE__, #cond); \
            s_fails++;                                                                 \
        }                                                                              \
    } while (0)

static uint32_t s_seed = 12345;

static uint32_t rnd(void)   /* xorshift32: repeatable */
{
    s_seed ^= s_seed << 13;
    s_seed ^= s_seed >> 17;
    s_seed ^= s_seed << 5;
    return s_seed;
}

static uint32_t s_fixed;
static uint32_t fixed(void)
{
    return s_fixed;
}

/* Many rounds: each plays every story once; no story twice in a row, even
 * across rounds; with three or more, every story starts a round sometimes. */
static void rounds(int count)
{
    sc_bag_t b;
    sc_bag_init(&b);
    int prev = -1;
    int firsts[SC_BAG_MAX] = { 0 };
    for (int r = 0; r < 300; r++) {
        int seen[SC_BAG_MAX] = { 0 };
        for (int n = 0; n < count; n++) {
            int i = sc_bag_pick(&b, count, rnd);
            CHECK(i >= 0 && i < count);
            if (i < 0 || i >= count) {
                return;
            }
            CHECK(seen[i] == 0);   /* no repeat within a round */
            seen[i]++;
            CHECK(count == 1 || i != prev);   /* never twice in a row */
            if (n == 0) {
                firsts[i]++;
            }
            prev = i;
            CHECK(sc_bag_played(&b, count) == n + 1);
        }
    }
    /* The order really is shuffled. (Two stories can only alternate: the one
     * that didn't end a round starts the next.) */
    for (int i = 0; count > 2 && i < count; i++) {
        CHECK(firsts[i] > 0);
    }
}

/* Saved by an older firmware, or for more stories than there are now. */
static void mended(void)
{
    sc_bag_t b = { .played = 0xFFFFFFF0u, .last = 9 };
    int i = sc_bag_pick(&b, 4, rnd);   /* stories 0-3: none played, last unknown */
    CHECK(i >= 0 && i < 4 && b.played == (1u << i) && b.last == i);

    b = (sc_bag_t){ .played = 0x7u, .last = 2 };   /* 0, 1, 2 played of 4: 3 is next */
    CHECK(sc_bag_pick(&b, 4, rnd) == 3);
    /* A new round, whatever the random number, doesn't start with 3. */
    for (s_fixed = 0; s_fixed < 8; s_fixed++) {
        sc_bag_t c = b;
        CHECK(sc_bag_pick(&c, 4, fixed) != 3);
    }

    b = (sc_bag_t){ .played = 0, .last = -7 };
    CHECK(sc_bag_pick(&b, 3, rnd) >= 0 && b.last >= 0);

    sc_bag_init(&b);
    CHECK(sc_bag_pick(&b, 0, rnd) == -1 && sc_bag_pick(&b, SC_BAG_MAX + 1, rnd) == -1);
    CHECK(sc_bag_played(&b, 0) == 0);
}

/* All 32: the bag's full width. */
static void full(void)
{
    sc_bag_t b;
    sc_bag_init(&b);
    uint32_t got = 0;
    for (int n = 0; n < SC_BAG_MAX; n++) {
        got |= 1u << sc_bag_pick(&b, SC_BAG_MAX, rnd);
    }
    CHECK(got == 0xFFFFFFFFu && sc_bag_played(&b, SC_BAG_MAX) == SC_BAG_MAX);
}

int main(void)
{
    for (int count = 1; count <= 8; count++) {
        rounds(count);
    }
    rounds(16);
    mended();
    full();
    if (s_fails) {
        fprintf(stderr, "%d check(s) failed\n", s_fails);
        return 1;
    }
    puts("pick_test: ok");
    return 0;
}
