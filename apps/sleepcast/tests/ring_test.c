/*
 * Host test for the battery ring (main/sc_ring.h), under ASan and UBSan:
 * `tools/lab sleepcast test`.
 */
#include <stdio.h>

#include "sc_ring.h"

static int s_fails;

#define CHECK(cond)                                                                    \
    do {                                                                               \
        if (!(cond)) {                                                                 \
            fprintf(stderr, "%s:%d: CHECK(%s) failed\n", __FILE__, __LINE__, #cond); \
            s_fails++;                                                                 \
        }                                                                              \
    } while (0)

int main(void)
{
    CHECK(sc_ring_segments(0) == 0);
    CHECK(sc_ring_segments(-5) == 0);
    CHECK(sc_ring_segments(1) == 1);     /* nearly empty: one segment, not none */
    CHECK(sc_ring_segments(10) == 1);
    CHECK(sc_ring_segments(11) == 2);
    CHECK(sc_ring_segments(50) == 5);    /* half: 180 degrees */
    CHECK(sc_ring_segments(91) == 10);
    CHECK(sc_ring_segments(100) == 10);
    CHECK(sc_ring_segments(255) == 10);  /* whatever the gauge says */
    int last = 0;
    for (int pct = 0; pct <= 100; pct++) {
        int s = sc_ring_segments(pct);
        CHECK(s >= last && s <= SC_RING_SEGMENTS);   /* never shrinks as the battery fills */
        CHECK(s * 10 >= pct && (s - 1) * 10 < pct + (pct == 0 ? 10 : 0));   /* 10 % a segment */
        last = s;
    }
    CHECK((SC_RING_COLOUR & 0xFF) == 0);   /* no blue (R5) */
    CHECK(SC_RING_SEGMENTS * 36 == 360);
    if (s_fails) {
        fprintf(stderr, "%d check(s) failed\n", s_fails);
        return 1;
    }
    puts("ring_test: ok");
    return 0;
}
