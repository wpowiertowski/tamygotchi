/*
 * sleepcast's moon: pixel art drawn in code on a SC_MOON_N x SC_MOON_N grid of
 * cells, in the manner of the lab's other sprites (palette ramps, ordered
 * dither, an outline pass, a dithered halo), then scaled up whole-cell to fill
 * the screen. A sleepy crescent with craters, a closed eye and a few stars.
 * Plain C, no ESP-IDF headers: tests/moon_test.c checks it and writes a preview.
 *
 * Warm only (R5): every palette colour has no blue in it, and none is white.
 */
#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SC_MOON_N 64

enum {
    SC_MOON_BG = 0,
    SC_MOON_HALO_FAR,
    SC_MOON_HALO_NEAR,
    SC_MOON_STAR,
    SC_MOON_OUTLINE,
    SC_MOON_SHADE,
    SC_MOON_MID,
    SC_MOON_LIGHT,
    SC_MOON_HIGH,
    SC_MOON_CRATER,
    SC_MOON_CRATER_RIM,
    SC_MOON_EYE,
    SC_MOON_CHEEK,
    SC_MOON_COLOURS,
};

/* 0xRRGGBB per palette index. */
extern const uint32_t SC_MOON_PALETTE[SC_MOON_COLOURS];

/* Fills cells[y][x] with palette indices. Deterministic. */
void sc_moon_cells(uint8_t cells[SC_MOON_N][SC_MOON_N]);

#ifdef __cplusplus
}
#endif
