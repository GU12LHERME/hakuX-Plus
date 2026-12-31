/* The voice processor's idle voices against a guest that releases them as
 * the XDK's DirectSound does: its interrupt handler takes the FE's trap
 * (SE2FE_IDLE_VOICE and the voice's number), unlinks the voice and lets the
 * FE go on; later the voice's object is freed. DirectSound looks the number's
 * object up without a check: a trap for a voice already freed reads address
 * 0x64 and the title is gone (Marvel Ultimate Alliance, half an hour in).
 * Both sides run here on their own threads, the frames back to back. */
#include "hle_test.h"

#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "native/core/mmio.h"
#include "native/core/vm.h"
#include "native/dev/apu/apu_int.h"
#include "native/dev/dev.h"

/* ---- what the APU asks of the core and the phone */
static int g_irq;
static NcMmioDev g_dev;
void nc_log(const char *tag, const char *fmt, ...) { (void)tag; (void)fmt; }
void nc_irq_set(uint32_t irq, bool level) { (void)irq; __atomic_store_n(&g_irq, level, __ATOMIC_SEQ_CST); }
bool nc_paused(void) { return false; }
void nc_pause_wait(void) { }
void nc_pause_register(const char *name) { (void)name; }
void nc_pause_idle(bool idle) { (void)idle; }
uint64_t nc_ke_now_ns(void) { return 0; }
bool nc_mmio_retry(void) { return false; }
void nc_mmio_register(const NcMmioDev *dev) { g_dev = *dev; }
void hle_host_mem_set_dirty(uint32_t pa, uint32_t len) { (void)pa; (void)len; }
int apu_out_open(int cap, int samples, pthread_cond_t *wake) { (void)cap; (void)wake; return samples * 4; }
void apu_out_push(const void *frame, int bytes) { (void)frame; (void)bytes; }
int apu_out_queued(void) { return 0; }
unsigned nc_aci_pcm_take(int16_t (*out)[2], unsigned frames) { (void)out; (void)frames; return 0; }
void apu_out_stats(uint32_t *a, uint32_t *b) { *a = *b = 0; }

/* ---- the console: the voice table, the pages' table, silence */
enum { VOICES = 0x10000, SGE = 0x20000, NOTIFY = 0x30000, PCM = 0x100000, RAM = 4 << 20 };
#define END 0xFFFFu
#define VP 0x20000
static uint8_t *g_ram;
static uint32_t rd(uint32_t off) { return (uint32_t)g_dev.read(g_dev.opaque, off, 4); }
static void wr(uint32_t off, uint32_t v) { g_dev.write(g_dev.opaque, off, v, 4); }
static uint32_t *word(unsigned v, unsigned reg) { return (uint32_t *)(void *)(g_ram + VOICES + v * NV_PAVS_SIZE + reg); }
static uint32_t link_of(unsigned v) { return __atomic_load_n(word(v, NV_PAVS_VOICE_TAR_PITCH_LINK), __ATOMIC_ACQUIRE) & 0xFFFF; }
static void set_link(unsigned v, uint32_t to)
{
    uint32_t *w = word(v, NV_PAVS_VOICE_TAR_PITCH_LINK);
    __atomic_store_n(w, (*w & 0xFFFF0000u) | to, __ATOMIC_RELEASE);
}

/* ---- DirectSound's side of a voice */
#define N 24
#define FIRST 0x40u
static struct { bool client, listed, off; } g_v[N];
static unsigned g_taken, g_gone, g_live, g_released;

static void unlink_voice(unsigned v)
{
    const uint32_t top = rd(NV_PAPU_TVL2D);
    if (top == v) {
        wr(NV_PAPU_TVL2D, link_of(v));
    } else {
        uint32_t p = top;
        while (p != END && link_of(p) != v) {
            p = link_of(p);
        }
        HT_CHECK(p != END);
        if (p != END) {
            set_link(p, link_of(v));
        }
    }
    set_link(v, v);
    g_v[v - FIRST].listed = false;
}

/* The interrupt handler, as in DSOUND 5849 (its order of reads and writes) */
static void isr(void)
{
    const uint32_t ists = rd(NV_PAPU_ISTS);
    if (!(ists & NV_PAPU_ISTS_GINTSTS)) {
        return;
    }
    wr(NV_PAPU_ISTS, ists);
    if (ists & NV_PAPU_ISTS_FETINTSTS) {
        if ((rd(NV_PAPU_FECTL) & NV_PAPU_FECTL_FETRAPREASON) == NV_PAPU_FECTL_FETRAPREASON_REQUESTED) {
            const uint32_t method = rd(NV_PAPU_FEDECMETH) & 0xFFFF, v = rd(NV_PAPU_FEDECPARAM);
            if (method == SE2FE_IDLE_VOICE && v >= FIRST && v < FIRST + N) {
                g_taken++;
                if (!g_v[v - FIRST].client) {
                    g_gone++;                   /* here the title dies */
                } else if (g_v[v - FIRST].listed) {
                    if (*word(v, NV_PAVS_VOICE_PAR_STATE) & NV_PAVS_VOICE_PAR_STATE_ACTIVE_VOICE) {
                        g_live++;               /* here a sound just started is lost */
                    }
                    unlink_voice(v);
                }
            }
        }
        wr(NV_PAPU_FECTL, (rd(NV_PAPU_FECTL) & ~0x60u) | 0x80);
        wr(NV_PAPU_FECTL, rd(NV_PAPU_FECTL) & ~0xE0u);
    }
}

static void poll_irq(void)
{
    for (int k = 0; k < 4 && __atomic_load_n(&g_irq, __ATOMIC_SEQ_CST); k++) {
        isr();
    }
}

static void start_voice(unsigned v)
{
    memset(word(v, 0), 0, NV_PAVS_SIZE);
    *word(v, NV_PAVS_VOICE_CFG_FMT) = 1u << 28 | 1u << 30;
    *word(v, NV_PAVS_VOICE_PAR_NEXT) = 40 + v % 64;      /* over in two or three frames */
    *word(v, NV_PAVS_VOICE_CFG_HRTF_TARGET) = 0xFFFF;
    *word(v, NV_PAVS_VOICE_TAR_VOLA) = *word(v, NV_PAVS_VOICE_TAR_VOLB) = *word(v, NV_PAVS_VOICE_TAR_VOLC) = 0xFFF0FFF0u;
    g_v[v - FIRST].listed = true;
    wr(VP + NV1BA0_PIO_SET_ANTECEDENT_VOICE, 1u << 16 | END);
    wr(VP + NV1BA0_PIO_VOICE_ON, v);
}

static bool g_stop;
static void *frames(void *p)
{
    static float bins[NUM_MIXBINS][NUM_SAMPLES_PER_FRAME];
    MCPXAPUState *d = p;
    pthread_mutex_lock(&d->lock);
    while (!__atomic_load_n(&g_stop, __ATOMIC_RELAXED)) {
        mcpx_apu_vp_frame(d, bins);
        if (__atomic_exchange_n(&d->set_irq, false, __ATOMIC_SEQ_CST)) {
            wr(NV_PAPU_ISTS, 0);                /* its update_irq */
        }
    }
    pthread_mutex_unlock(&d->lock);
    return NULL;
}

int main(int argc, char **argv)
{
    const double secs = argc > 1 ? atof(argv[1]) : 1.0;
    g_ram = calloc(1, RAM);
    for (uint32_t p = 0; p < 256; p++) {
        const uint32_t at = PCM + p * 4096;
        memcpy(g_ram + SGE + p * 8, &at, 4);
    }
    static NcVm vm;
    vm.phys = g_ram;
    vm.ram_size = RAM;
    nc_dev_apu_init(&vm);           /* its own frames don't run: SECTL off */
    MCPXAPUState *d = g_state;
    wr(NV_PAPU_VPVADDR, VOICES);
    wr(NV_PAPU_VPSGEADDR, SGE);
    wr(NV_PAPU_FENADDR, NOTIFY);
    wr(NV_PAPU_TVL2D, END);
    wr(NV_PAPU_TVL3D, END);
    wr(NV_PAPU_TVLMP, END);
    wr(NV_PAPU_FETFORCE1, NV_PAPU_FETFORCE1_SE2FE_IDLE_VOICE);
    wr(NV_PAPU_IEN, 0xFFFFFFFFu);
    wr(NV_PAPU_FECTL, 0);
    pthread_t t;
    pthread_create(&t, NULL, frames, d);

    const int64_t t0 = apu_host_us();
    unsigned x = 12345, started = 0;
    while (apu_host_us() - t0 < (int64_t)(secs * 1e6)) {
        x = x * 1103515245u + 12345u;
        const unsigned i = (x >> 16) % N, v = FIRST + i;
        poll_irq();
        if (!g_v[i].client) {
            g_v[i].client = true;               /* a voice for a new sound */
            start_voice(v);
            started++;
        } else if (!g_v[i].listed) {
            g_v[i].client = false;              /* the sound's object freed (DirectSound's DPC and after) */
            g_released++;
        } else if (!((x >> 24) & 7)) {
            wr(VP + NV1BA0_PIO_VOICE_OFF, v);   /* or stopped before its end */
        }
        for (volatile unsigned k = (x >> 8) & 1023; k; k--) { }
    }
    __atomic_store_n(&g_stop, true, __ATOMIC_RELAXED);
    pthread_join(t, NULL);
    fprintf(stderr, "voices started %u, released %u; idle traps %u: %u for a voice already freed, %u for one playing\n",
            started, g_released, g_taken, g_gone, g_live);
    HT_CHECK(g_released > 100);
    HT_EQ_U32(g_gone, 0);
    HT_EQ_U32(g_live, 0);
    return ht_failures != 0;
}
