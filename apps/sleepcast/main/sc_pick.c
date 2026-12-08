/* sleepcast's story order (sc_pick.h). No ESP-IDF headers: host-tested. */
#include "sc_pick.h"

static uint32_t all_of(int count)
{
    return count >= SC_BAG_MAX ? 0xFFFFFFFFu : (1u << count) - 1u;
}

static int bits(uint32_t v)
{
    int n = 0;
    for (; v; v &= v - 1) {
        n++;
    }
    return n;
}

void sc_bag_init(sc_bag_t *b)
{
    b->played = 0;
    b->last = -1;
}

int sc_bag_pick(sc_bag_t *b, int count, uint32_t (*rnd)(void))
{
    if (count < 1 || count > SC_BAG_MAX) {
        return -1;
    }
    const uint32_t all = all_of(count);
    b->played &= all;
    if (b->last < -1 || b->last >= count) {
        b->last = -1;
    }
    if (b->played == all) {
        b->played = 0;   /* every story played: a new round */
    }
    uint32_t left = all & ~b->played;
    if (b->last >= 0 && (left & (1u << b->last)) && bits(left) > 1) {
        left &= ~(1u << b->last);   /* a new round doesn't start with the one just heard */
    }
    int k = (int)(rnd() % (uint32_t)bits(left));
    int i = 0;
    for (; i < count; i++) {
        if ((left & (1u << i)) && k-- == 0) {
            break;
        }
    }
    b->played |= 1u << i;
    b->last = i;
    return i;
}

int sc_bag_played(const sc_bag_t *b, int count)
{
    return count < 1 || count > SC_BAG_MAX ? 0 : bits(b->played & all_of(count));
}
