/*
 * Host test for the AXP2101 power outputs (include/lab_rails.h), under ASan
 * and UBSan. `tools/lab sleepcast test` runs it, so CI does.
 */
#include <stdio.h>

#include "lab_rails.h"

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
    /* A board fresh from the factory (board 2, 2026-12-13): all on. */
    lab_rails_t r = lab_rails_keep((lab_rails_t){ 0x0F, 0xFF, 0x01 }, LAB_RAIL_ALDO1);
    CHECK(r.dcdc == 0x01 && r.ldo0 == 0x01 && r.ldo1 == 0x00);

    /* Without the codecs' rail. */
    r = lab_rails_keep((lab_rails_t){ 0x0F, 0xFF, 0x01 }, 0);
    CHECK(r.dcdc == 0x01 && r.ldo0 == 0x00 && r.ldo1 == 0x00);

    /* Whatever the registers held: the ESP32's own rail stays on, only what
     * was asked for is on, bits that aren't enables don't change, and doing
     * it twice changes nothing. */
    for (unsigned v = 0; v < 256; v++) {
        for (unsigned keep = 0; keep < 4; keep++) {
            const lab_rails_t was = { (uint8_t)v, (uint8_t)(v * 7), (uint8_t)(v * 13) };
            r = lab_rails_keep(was, keep);
            CHECK((r.dcdc & 0x1F) == 0x01);
            CHECK((r.dcdc & 0xE0) == (was.dcdc & 0xE0));
            CHECK(r.ldo0 == (keep & LAB_RAIL_ALDO1 ? 0x01 : 0x00));
            CHECK(r.ldo1 == (was.ldo1 & 0xFE));
            const lab_rails_t again = lab_rails_keep(r, keep);
            CHECK(again.dcdc == r.dcdc && again.ldo0 == r.ldo0 && again.ldo1 == r.ldo1);
        }
    }
    if (s_fails) {
        fprintf(stderr, "%d check(s) failed\n", s_fails);
        return 1;
    }
    puts("rails_test: ok");
    return 0;
}
