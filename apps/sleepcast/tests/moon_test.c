/*
 * Host test for sleepcast's moon (main/sc_moon.c): R5's colours, the shape,
 * and a preview. `tools/lab sleepcast test` runs it; with an argument it also
 * writes the moon as a PPM, each cell 7 x 7 pixels as on the panel.
 */
#include <stdio.h>

#include "sc_moon.h"

static int s_fails;

#define CHECK(cond)                                                                    \
    do {                                                                               \
        if (!(cond)) {                                                                 \
            fprintf(stderr, "%s:%d: CHECK(%s) failed\n", __FILE__, __LINE__, #cond); \
            s_fails++;                                                                 \
        }                                                                              \
    } while (0)

int main(int argc, char **argv)
{
    /* R5: no blue anywhere, nothing white; warm means red at least green. */
    for (int i = 0; i < SC_MOON_COLOURS; i++) {
        uint32_t c = SC_MOON_PALETTE[i];
        unsigned r = c >> 16, g = (c >> 8) & 0xff, b = c & 0xff;
        CHECK(b == 0);
        CHECK(r >= g);
        CHECK(r < 0xe0);   /* dim: the brightest is deep honey, not white */
    }

    static uint8_t cells[SC_MOON_N][SC_MOON_N], again[SC_MOON_N][SC_MOON_N];
    sc_moon_cells(cells);
    sc_moon_cells(again);
    unsigned counts[SC_MOON_COLOURS] = { 0 };
    int same = 1;
    for (int y = 0; y < SC_MOON_N; y++) {
        for (int x = 0; x < SC_MOON_N; x++) {
            CHECK(cells[y][x] < SC_MOON_COLOURS);
            counts[cells[y][x] < SC_MOON_COLOURS ? cells[y][x] : 0]++;
            same &= cells[y][x] == again[y][x];
        }
    }
    CHECK(same);   /* deterministic */
    unsigned body = counts[SC_MOON_SHADE] + counts[SC_MOON_MID] + counts[SC_MOON_LIGHT] + counts[SC_MOON_HIGH];
    CHECK(body > 300 && body < 1600);   /* a crescent, neither a sliver nor a full disc */
    CHECK(counts[SC_MOON_OUTLINE] > 60);
    CHECK(counts[SC_MOON_HALO_FAR] + counts[SC_MOON_HALO_NEAR] > 100);
    CHECK(counts[SC_MOON_EYE] == 5 && counts[SC_MOON_STAR] == 5);
    /* Everything stays inside the round panel: the grid's corners are empty. */
    CHECK(cells[0][0] == SC_MOON_BG && cells[0][SC_MOON_N - 1] == SC_MOON_BG);
    CHECK(cells[SC_MOON_N - 1][0] == SC_MOON_BG && cells[SC_MOON_N - 1][SC_MOON_N - 1] == SC_MOON_BG);

    if (argc > 1) {
        FILE *f = fopen(argv[1], "wb");
        CHECK(f != NULL);
        if (f) {
            const int cell = 7, n = SC_MOON_N * cell;
            fprintf(f, "P6\n%d %d\n255\n", n, n);
            for (int py = 0; py < n; py++) {
                for (int px = 0; px < n; px++) {
                    uint32_t c = SC_MOON_PALETTE[cells[py / cell][px / cell]];
                    fputc((int)(c >> 16), f);
                    fputc((int)((c >> 8) & 0xff), f);
                    fputc((int)(c & 0xff), f);
                }
            }
            fclose(f);
        }
    }

    if (s_fails) {
        fprintf(stderr, "%d check(s) failed\n", s_fails);
        return 1;
    }
    puts("moon_test: ok");
    return 0;
}
