/* The sound DSPs' two engines, the interpreter and the JIT (dsp/dsp_jit.c),
 * on one program: the same memory after each frame, also when the program is
 * changed under them and when one takes over from the other. */
#include "hle_test.h"

#include <stdarg.h>
#include <stdlib.h>
#include <time.h>

#include "native/dev/apu/apu_base.h"
#include "native/dev/apu/dsp/dsp.h"
#include "native/dev/apu/dsp/dsp_jit.h"
#include "native/dev/apu/dsp/dsp_state.h"

void nc_log(const char *tag, const char *fmt, ...) { (void)tag; (void)fmt; }

/* the guest's memory the DSPs' DMA reads and writes */
static uint8_t g_mem[2][0x10000];
static int g_which;

static void scratch(void *o, uint8_t *p, uint32_t a, size_t n, bool dir)
{
    (void)o;
    if (a + n <= sizeof(g_mem[0])) {
        memcpy(dir ? g_mem[g_which] + a : p, dir ? p : g_mem[g_which] + a, n);
    }
}
static void fifo(void *o, uint8_t *p, unsigned i, size_t n, bool dir) { (void)o; (void)p; (void)i; (void)n; (void)dir; }

static const uint32_t k_prog[] = {
    0x60F400, 0x001400,     /* move #$1400,r0       the mix buffer */
    0x44F400, 0x400000,     /* move #$400000,x0     a half */
    0x062080, 0x000008,     /* do #32,$9 */
    0x46E000,               /*   move x:(r0),y0 */
    0x2000D0,               /*   mpy x0,y0,a */
    0x565800,               /*   move a,x:(r0)+ */
    0x08F497, 0x000000,     /* movep #0,x:<<$FFFFD7 DMA configuration */
    0x08F494, 0x000100,     /* movep #$100,x:<<$FFFFD4  its next block, X:$100 */
    0x08F496, 0x000001,     /* movep #1,x:<<$FFFFD6 start */
    0x08F484, 0x000001,     /* movep #1,x:<<$FFFFC4 the frame's end */
    0x0C0000,               /* jmp $0 */
};

static void load(DSPState *d)
{
    for (unsigned i = 0; i < ARRAY_SIZE(k_prog); i++) {
        dsp_write_memory(d, 'P', i, k_prog[i]);
    }
    for (int i = 0; i < 32; i++) {
        d->core.mixbuffer[i] = 0x7FFFFF - i * 0x011111;
    }
    /* the DMA's block: 32 words of X:$1400 to the scratch buffer's start */
    const uint32_t block[7] = { 0x004000, 0x000002 | 0xF << 5 | 2 << 10, 32, 0x001400, 0, 0, 0xFFFF };
    for (unsigned i = 0; i < 7; i++) {
        dsp_write_memory(d, 'X', 0x100 + i, block[i]);
    }
}

static void frame(DSPState *d, int which)
{
    g_which = which;
    dsp_start_frame(d);
    dsp_set_idle(d, false);
    dsp_set_cycles(d, 0);
    int n = 0;
    do {
        dsp_run(d, 1000);
    } while (!dsp_idle(d) && ++n < 100);
    HT_CHECK(dsp_idle(d));
}

static void same(DSPState *a, DSPState *b)
{
    HT_CHECK(!memcmp(a->core.mixbuffer, b->core.mixbuffer, sizeof(a->core.mixbuffer)));
    HT_CHECK(!memcmp(a->core.xram, b->core.xram, sizeof(a->core.xram)));
    HT_CHECK(!memcmp(a->core.yram, b->core.yram, sizeof(a->core.yram)));
    HT_CHECK(!memcmp(g_mem[0], g_mem[1], sizeof(g_mem[0])));
}

static double secs(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec + (double)t.tv_nsec * 1e-9;
}

int main(void)
{
    DSPState *a = dsp_init(NULL, scratch, fifo), *b = dsp_init(NULL, scratch, fifo);
    load(a);
    load(b);
    const bool jit = dsp_set_jit(b, true);
    HT_CHECK(jit == dsp_jit_built());
    fprintf(stderr, "the JIT: %s\n", jit ? "built" : "not built, the interpreter against itself");

    frame(a, 0);
    frame(b, 1);
    HT_CHECK(a->core.mixbuffer[0] == 0x3FFFFF);
    uint32_t w;
    memcpy(&w, g_mem[0], 4);
    HT_CHECK(w == 0x3FFFFF);
    same(a, b);

    /* the program changed: a quarter from here on */
    dsp_write_memory(a, 'P', 3, 0x200000);
    dsp_write_memory(b, 'P', 3, 0x200000);
    frame(a, 0);
    frame(b, 1);
    HT_CHECK(a->core.mixbuffer[0] == 0x0FFFFF);
    same(a, b);

    /* a savestate's round trip, then the interpreter in the JIT's place, and back */
    dsp_before_save(b);
    dsp_after_load(b);
    frame(a, 0);
    frame(b, 1);
    same(a, b);
    for (int k = 0; k < 2; k++) {
        dsp_set_jit(b, k);
        load(a);
        load(b);
        frame(a, 0);
        frame(b, 1);
        same(a, b);
    }

    double t[2];
    for (int k = 0; k < 2; k++) {
        const double from = secs();
        for (int i = 0; i < 20000; i++) {
            frame(k ? b : a, k);
        }
        t[k] = (secs() - from) * 1e6 / 20000;
    }
    fprintf(stderr, "a frame: the interpreter %.2f us, the other %.2f us\n", t[0], t[1]);
    same(a, b);
    uint64_t blocks, ns;
    dsp_jit_stats(b, &blocks, &ns);
    fprintf(stderr, "blocks compiled: %llu, %.2f ms\n", (unsigned long long)blocks, (double)ns * 1e-6);
    dsp_destroy(a);
    dsp_destroy(b);
    return ht_failures != 0;
}
