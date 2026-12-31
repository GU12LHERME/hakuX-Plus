#include "hw/xbox/hle/front/arena.h"
#include "hle_test.h"

static HleArena a;

static void test_alloc_wrap_retire(void)
{
    hle_arena_init(&a, 1024);
    HT_EQ_U32(hle_arena_alloc(&a, 100, 16, 1), 0);
    HT_EQ_U32(hle_arena_alloc(&a, 100, 16, 1), 112);        /* merged block [0,212) */
    HT_EQ_U32(hle_arena_alloc(&a, 500, 16, 2), 224);        /* block [212,724) */
    HT_EQ_U32(hle_arena_alloc(&a, 400, 16, 3), HLE_ARENA_FULL);
    hle_arena_retire(&a, 1);
    HT_EQ_U32(hle_arena_alloc(&a, 200, 16, 3), 736);        /* [724,936) */
    HT_EQ_U32(hle_arena_alloc(&a, 200, 16, 3), 0);          /* wraps; tail is 212 */
    HT_EQ_U32(hle_arena_alloc(&a, 100, 16, 4), HLE_ARENA_FULL);
    HT_EQ_U32(hle_arena_used(&a), 512 + 212 + 288);
    hle_arena_retire(&a, 3);
    HT_EQ_U32(hle_arena_used(&a), 0);
    HT_EQ_U32(hle_arena_alloc(&a, 1024, 16, 5), 0);         /* empty -> rewinds */
}

/* a draw's blocks while something is submitted and waited for in between */
static void test_hold(void)
{
    hle_arena_init(&a, 4096);
    hle_arena_alloc(&a, 64, 16, 7);
    /* without the hold: the vertices' block is free again */
    const uint32_t lost = hle_arena_alloc(&a, 64, 16, 7);
    hle_arena_retire(&a, 7);
    HT_EQ_U32(hle_arena_alloc(&a, 128, 16, 8), 0);
    HT_CHECK(lost < 128);
    /* with it, it lives through that submission, and goes with the draw's */
    hle_arena_retire(&a, 8);
    hle_arena_alloc(&a, 64, 16, 9);
    hle_arena_hold(&a);
    const uint32_t vb = hle_arena_alloc(&a, 64, 16, 9);
    hle_arena_retire(&a, 9);
    const uint32_t cb = hle_arena_alloc(&a, 256, 16, 10);
    HT_CHECK(cb >= vb + 64);
    HT_CHECK(hle_arena_oldest(&a) == HLE_ARENA_HELD);
    hle_arena_release(&a, 10);
    HT_CHECK(hle_arena_oldest(&a) == 10);
    HT_EQ_U32(a.nb, 1);
    hle_arena_retire(&a, 9);
    HT_EQ_U32(hle_arena_used(&a), 320);
    hle_arena_retire(&a, 10);
    HT_EQ_U32(hle_arena_used(&a), 0);
    /* thousands of draws of a submission stay one block, across the wrap */
    uint64_t v = 11;
    uint32_t total = 0;
    for (unsigned i = 0; i < 20000; i++) {
        hle_arena_hold(&a);
        const uint32_t x = hle_arena_alloc(&a, 48, 16, v), y = hle_arena_alloc(&a, 80, 16, v);
        HT_CHECK(x != HLE_ARENA_FULL && y != HLE_ARENA_FULL);
        hle_arena_release(&a, v);
        HT_CHECK(a.nb <= 6);
        total += x + y;
        if (i % 8 == 7) {
            hle_arena_retire(&a, v - 2);
            v++;
        }
    }
    HT_CHECK(total > 0);
    /* nothing made while held, and a second release: nothing changes */
    const unsigned nb = a.nb;
    hle_arena_hold(&a);
    hle_arena_release(&a, v + 1);
    hle_arena_release(&a, v + 2);
    HT_EQ_U32(a.nb, nb);
    HT_CHECK(hle_arena_oldest(&a) < v);
}

int main(void)
{
    HT_RUN(test_alloc_wrap_retire);
    HT_RUN(test_hold);
    HT_DONE();
}
