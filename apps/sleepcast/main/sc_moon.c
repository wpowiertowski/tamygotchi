/* sleepcast's moon (sc_moon.h): drawn cell by cell. */
#include "sc_moon.h"

#include <math.h>
#include <stdbool.h>
#include <string.h>

/* Warm ramps, blue always 0: deep amber to honey. Dim on purpose; the panel's
 * brightness does the glowing (sc_ui). */
const uint32_t SC_MOON_PALETTE[SC_MOON_COLOURS] = {
    [SC_MOON_BG] = 0x000000,
    [SC_MOON_HALO_FAR] = 0x1a0a00,
    [SC_MOON_HALO_NEAR] = 0x2c1400,
    [SC_MOON_STAR] = 0x6a3c00,
    [SC_MOON_OUTLINE] = 0x2a1000,
    [SC_MOON_SHADE] = 0x5c2c00,
    [SC_MOON_MID] = 0x8c4c00,
    [SC_MOON_LIGHT] = 0xb46c00,
    [SC_MOON_HIGH] = 0xd08a00,
    [SC_MOON_CRATER] = 0x6c3400,
    [SC_MOON_CRATER_RIM] = 0xa05e00,
    [SC_MOON_EYE] = 0x2a1000,
    [SC_MOON_CHEEK] = 0x9a3000,
};

/* 4x4 ordered dither, thresholds in (0, 1). */
static float bayer(int x, int y)
{
    static const uint8_t B[4][4] = { { 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 } };
    return (B[y & 3][x & 3] + 0.5f) / 16.0f;
}

/* The moon's disc and the shadow disc that cuts the crescent out of it,
 * shifted so the crescent itself, not the whole disc, sits mid-screen. */
#define SX 5   /* 7, then 2 cells left at the owner's request */
#define SY (-2)
#define CX (31.5f + SX)
#define CY (32.5f + SY)
#define R 23.0f
#define CUT_X (CX + 10.5f)
#define CUT_Y (CY - 7.0f)
#define CUT_R 20.5f

static bool on_body(float x, float y)
{
    float dx = x - CX, dy = y - CY, cx = x - CUT_X, cy = y - CUT_Y;
    return dx * dx + dy * dy <= R * R && cx * cx + cy * cy > CUT_R * CUT_R;
}

typedef struct {
    float x, y, r;
} crater_t;

static const crater_t CRATERS[] = {
    { 16.0f + SX, 44.5f + SY, 3.0f },
    { 25.0f + SX, 50.0f + SY, 2.0f },
    { 12.0f + SX, 23.0f + SY, 1.6f },
    { 30.5f + SX, 46.0f + SY, 1.4f },
};

/* Sleepy face in the crescent's broad part: a closed eye (a little smiling
 * arc) and a warm cheek below it. */
#define EYE_X (14 + SX)
#define EYE_Y (32 + SY)
#define HALO_IN 1.5f   /* the halo's ring, in cells from the crescent */
#define HALO_OUT 8.5f

void sc_moon_cells(uint8_t cells[SC_MOON_N][SC_MOON_N])
{
    memset(cells, SC_MOON_BG, SC_MOON_N * SC_MOON_N);
    const float lx = -0.55f, ly = -0.45f, lz = 0.70f;   /* light from the upper left, in front */

    for (int y = 0; y < SC_MOON_N; y++) {
        for (int x = 0; x < SC_MOON_N; x++) {
            float px = x + 0.5f, py = y + 0.5f;
            float dx = px - CX, dy = py - CY;
            float d = sqrtf(dx * dx + dy * dy);
            float t = bayer(x, y);

            if (on_body(px, py)) {
                /* Sphere shading, dithered between four tones. */
                float nx = dx / R, ny = dy / R, nn = nx * nx + ny * ny;
                float nz = nn < 1.0f ? sqrtf(1.0f - nn) : 0.0f;
                float l = nx * lx + ny * ly + nz * lz;
                l = l < 0 ? 0 : l;
                float v = l * 3.2f + (t - 0.5f) * 0.9f;
                cells[y][x] = v > 2.4f ? SC_MOON_HIGH : v > 1.6f ? SC_MOON_LIGHT : v > 0.7f ? SC_MOON_MID : SC_MOON_SHADE;
                for (unsigned i = 0; i < sizeof(CRATERS) / sizeof(CRATERS[0]); i++) {
                    float cx = px - CRATERS[i].x, cy = py - CRATERS[i].y, cd = sqrtf(cx * cx + cy * cy);
                    if (cd <= CRATERS[i].r) {
                        /* A dent: dark, with a lit rim on its lower right (the light comes from the upper left). */
                        bool rim = cd > CRATERS[i].r - 1.0f && cx + cy > 0.4f * CRATERS[i].r;
                        cells[y][x] = rim ? SC_MOON_CRATER_RIM : SC_MOON_CRATER;
                    }
                }
            }
            (void)d;
        }
    }

    /* The halo hugs the crescent: sparse dots by distance to the nearest
     * crescent cell, thinning outwards. */
    for (int y = 0; y < SC_MOON_N; y++) {
        for (int x = 0; x < SC_MOON_N; x++) {
            if (cells[y][x] != SC_MOON_BG) {
                continue;
            }
            float best = HALO_OUT * HALO_OUT;
            const int reach = (int)HALO_OUT + 1;
            for (int j = y - reach; j <= y + reach; j++) {
                for (int i = x - reach; i <= x + reach; i++) {
                    if (j < 0 || i < 0 || j >= SC_MOON_N || i >= SC_MOON_N || !on_body(i + 0.5f, j + 0.5f)) {
                        continue;
                    }
                    float dd = (float)((i - x) * (i - x) + (j - y) * (j - y));
                    best = dd < best ? dd : best;
                }
            }
            float d = sqrtf(best);
            if (d > HALO_IN && d < HALO_OUT) {
                float density = 0.55f * (1.0f - (d - HALO_IN) / (HALO_OUT - HALO_IN));
                if (bayer(x, y) < density) {
                    cells[y][x] = d < (HALO_IN + HALO_OUT) / 2 ? SC_MOON_HALO_NEAR : SC_MOON_HALO_FAR;
                }
            }
        }
    }

    /* The closed eye: a 5-cell arc curving down (a sleepy smile), lashes at its ends. */
    static const int8_t EYE[][2] = { { -2, 0 }, { -1, 1 }, { 0, 1 }, { 1, 1 }, { 2, 0 } };
    for (unsigned i = 0; i < sizeof(EYE) / sizeof(EYE[0]); i++) {
        cells[EYE_Y + EYE[i][1]][EYE_X + EYE[i][0]] = SC_MOON_EYE;
    }
    /* A warm cheek under it, toward the outer edge. */
    static const int8_t CHEEK[][2] = { { -2, 3 }, { -1, 3 }, { 0, 3 }, { -2, 4 }, { -1, 4 } };
    for (unsigned i = 0; i < sizeof(CHEEK) / sizeof(CHEEK[0]); i++) {
        cells[EYE_Y + CHEEK[i][1]][EYE_X + CHEEK[i][0]] = SC_MOON_CHEEK;
    }

    /* Outline: a body cell (moon tones) next to an empty one becomes the outline. */
    static uint8_t copy[SC_MOON_N][SC_MOON_N];
    memcpy(copy, cells, sizeof(copy));
    for (int y = 1; y < SC_MOON_N - 1; y++) {
        for (int x = 1; x < SC_MOON_N - 1; x++) {
            uint8_t c = copy[y][x];
            bool body = c >= SC_MOON_SHADE && c != SC_MOON_EYE;
            if (!body) {
                continue;
            }
            const uint8_t n[4] = { copy[y - 1][x], copy[y + 1][x], copy[y][x - 1], copy[y][x + 1] };
            for (int k = 0; k < 4; k++) {
                if (n[k] < SC_MOON_OUTLINE) {
                    cells[y][x] = SC_MOON_OUTLINE;
                    break;
                }
            }
        }
    }

    /* A few stars inside the round screen: a centre and four arms. */
    static const int8_t STARS[][2] = { { 50, 13 }, { 55, 33 }, { 46, 52 }, { 11, 11 }, { 8, 46 } };
    for (unsigned i = 0; i < sizeof(STARS) / sizeof(STARS[0]); i++) {
        int sx = STARS[i][0], sy = STARS[i][1];
        cells[sy][sx] = SC_MOON_STAR;
        if (i < 3) {   /* the bigger ones get arms, in the far halo tone */
            cells[sy - 1][sx] = cells[sy + 1][sx] = cells[sy][sx - 1] = cells[sy][sx + 1] = SC_MOON_HALO_NEAR;
        }
    }
}
