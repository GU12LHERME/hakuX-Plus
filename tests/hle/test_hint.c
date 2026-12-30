#include "hw/xbox/hle/util/hint.h"
#include "hle_test.h"

static void test_scaled(void)
{
    HT_CHECK(hle_hint_scaled(0, 16000000) == 0);                /* nothing ran */
    HT_CHECK(hle_hint_scaled(5, 0) == 0);
    HT_CHECK(hle_hint_scaled(40000000, 33366666) == HLE_HINT_FRAME_NS);     /* never over a frame */
    /* half of a 30 fps frame and half of a 60 fps one are the same load */
    const int64_t a = hle_hint_scaled(16683333, 33366666), b = hle_hint_scaled(8341666, 16683333);
    HT_CHECK(a - b < 10 && b - a < 10);
    HT_CHECK(a < HLE_HINT_TARGET_NS);
    /* a thread busy the whole of a late frame asks for more */
    HT_CHECK(hle_hint_scaled(49000000, 50000000) > HLE_HINT_TARGET_NS);
}

int main(void)
{
    HT_RUN(test_scaled);
    HT_DONE();
}
