/*
 * The AXP2101's power outputs on the Waveshare 1.75C, as plain C: what its
 * three enable registers should hold. No ESP-IDF headers, so it runs on the
 * host under the sanitizers (tests/rails_test.c). Apps use lab_pmu.h.
 *
 * Of its 14 outputs the board connects two (the Muse SDK's board file, from
 * the schematic), and only those can be asked for.
 */
#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    LAB_RAIL_DCDC1 = 1u << 0,   /* VCC3V3: the ESP32 itself; always kept */
    LAB_RAIL_ALDO1 = 1u << 1,   /* A3V3: both audio codecs (ES8311, ES7210) */
} lab_rail_t;

typedef struct {
    uint8_t dcdc;   /* 0x80: bits 4:0 = DCDC5 to DCDC1; the top bits aren't enables */
    uint8_t ldo0;   /* 0x90: from bit 0, ALDO1-4, BLDO1-2, CPUSLDO, DLDO1 */
    uint8_t ldo1;   /* 0x91: bit 0 = DLDO2; the rest aren't enables */
} lab_rails_t;

/* The registers with the rails in keep (lab_rail_t bits) and DCDC1 on, every
 * other output off, and the bits that aren't enables as they were. */
static inline lab_rails_t lab_rails_keep(lab_rails_t now, unsigned keep)
{
    return (lab_rails_t){
        .dcdc = (uint8_t)((now.dcdc & 0xE0) | 0x01),
        .ldo0 = keep & LAB_RAIL_ALDO1 ? 0x01 : 0x00,
        .ldo1 = (uint8_t)(now.ldo1 & 0xFE),
    };
}

#ifdef __cplusplus
}
#endif
