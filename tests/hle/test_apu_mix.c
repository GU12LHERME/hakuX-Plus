/* The voice processor whole (native/dev/apu), a guest's voices in a fake
 * console's memory, down to the samples that go to the phone: how loud each
 * ear hears them. The app's mix (vp/downmix.h) and the one before it
 * (NC_APU_MIX=0). */
#include "hle_test.h"

#include <math.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdlib.h>

#include "native/core/mmio.h"
#include "native/core/vm.h"
#include "native/dev/apu/apu_int.h"
#include "native/dev/dev.h"

/* ---- what the APU asks of the core and the phone */
void nc_log(const char *tag, const char *fmt, ...) { (void)tag; (void)fmt; }
void nc_irq_set(uint32_t irq, bool level) { (void)irq; (void)level; }
bool nc_paused(void) { return false; }
void nc_pause_wait(void) { }
void nc_pause_register(const char *name) { (void)name; }
void nc_pause_idle(bool idle) { (void)idle; }
uint64_t nc_ke_now_ns(void) { return 0; }
bool nc_mmio_retry(void) { return false; }
void nc_mmio_register(const NcMmioDev *dev) { (void)dev; }
void hle_host_mem_set_dirty(uint32_t pa, uint32_t len) { (void)pa; (void)len; }
int apu_out_open(int cap, int samples, pthread_cond_t *wake) { (void)cap; (void)wake; return samples * 4; }
void apu_out_push(const void *frame, int bytes) { (void)frame; (void)bytes; }
int apu_out_queued(void) { return 0; }
unsigned nc_aci_pcm_take(int16_t (*out)[2], unsigned frames) { (void)out; (void)frames; return 0; }
void apu_out_stats(uint32_t *a, uint32_t *b) { *a = *b = 0; }

/* ---- the console: the voice table, the pages' table, a second of a tone */
enum { VOICES = 0x10000, SGE = 0x20000, NOTIFY = 0x30000, PCM = 0x100000, RAM = 4 << 20 };
#define TONE 16384      /* half scale, 1 kHz: 0.354 rms */
static uint8_t *g_ram;

static void w32(uint32_t pa, uint32_t v) { memcpy(g_ram + pa, &v, 4); }
#define V(v, reg) (VOICES + (v) * NV_PAVS_SIZE + (reg))
#define END 0xFFFFu

static uint32_t vol(float db)       /* 1/64 dB down, 0xFFF: off */
{
    return db <= -63.9f ? 0xFFF : (uint32_t)lrintf(-db * 64.0f);
}

/* A looping voice on the tone (stereo: the same in both channels, or in one),
 * at db[i] in bin[i] */
static void voice(unsigned v, unsigned next, bool stereo, const int *bin, const float *db, int n)
{
    uint32_t b[8] = { 0 }, a[8];
    for (int i = 0; i < 8; i++) {
        b[i] = i < n ? (uint32_t)bin[i] : 0;
        a[i] = i < n ? vol(db[i]) : 0xFFF;
    }
    memset(g_ram + V(v, 0), 0, NV_PAVS_SIZE);
    w32(V(v, NV_PAVS_VOICE_CFG_VBIN), b[0] | b[1] << 5 | b[2] << 10 | b[3] << 16 | b[4] << 21 | b[5] << 26);
    w32(V(v, NV_PAVS_VOICE_CFG_FMT), b[6] | b[7] << 5 | (stereo ? 1u : 0u) << 16 | NV_PAVS_VOICE_CFG_FMT_LOOP |
                                         (stereo ? NV_PAVS_VOICE_CFG_FMT_STEREO : 0) | 1u << 28 | 1u << 30);
    w32(V(v, NV_PAVS_VOICE_CUR_PSL_START), stereo ? 0x40000 : 0);
    w32(V(v, NV_PAVS_VOICE_PAR_STATE), NV_PAVS_VOICE_PAR_STATE_ACTIVE_VOICE);
    w32(V(v, NV_PAVS_VOICE_PAR_NEXT), 47999);
    w32(V(v, NV_PAVS_VOICE_CFG_HRTF_TARGET), 0xFFFF);
    w32(V(v, NV_PAVS_VOICE_TAR_VOLA), (a[6] & 15) | a[0] << 4 | (a[7] & 15) << 16 | a[1] << 20);
    w32(V(v, NV_PAVS_VOICE_TAR_VOLB), (a[6] >> 4 & 15) | a[2] << 4 | (a[7] >> 4 & 15) << 16 | a[3] << 20);
    w32(V(v, NV_PAVS_VOICE_TAR_VOLC), (a[6] >> 8 & 15) | a[4] << 4 | (a[7] >> 8 & 15) << 16 | a[5] << 20);
    w32(V(v, NV_PAVS_VOICE_TAR_PITCH_LINK), next);
}

static MCPXAPUState *g;
static float g_peak;

/* n frames (32 samples each): each ear's level, dB against the tone's own */
static void hear_from(int from, int n, float *l, float *r)
{
    static float bins[NUM_MIXBINS][NUM_SAMPLES_PER_FRAME];
    double e[2] = { 0 };
    g_peak = 0.0f;
    for (int f = -from; f < n; f++) {
        memset(bins, 0, sizeof(bins));
        memset(g->monitor.frame_buf, 0, sizeof(g->monitor.frame_buf));
        mcpx_apu_vp_frame(g, bins);
        if (f < 0) {
            continue;
        }
        for (int i = 0; i < NUM_SAMPLES_PER_FRAME; i++) {
            for (int ch = 0; ch < 2; ch++) {
                const float s = g->monitor.frame_buf[(g->ep_frame_div % 8) * NUM_SAMPLES_PER_FRAME + i][ch];
                e[ch] += (double)s * s;
                g_peak = fmaxf(g_peak, fabsf(s));
            }
        }
    }
    const double ref = (double)TONE * TONE / 2 * n * NUM_SAMPLES_PER_FRAME;
    *l = (float)(10.0 * log10(e[0] / ref + 1e-12));
    *r = (float)(10.0 * log10(e[1] / ref + 1e-12));
}

/* the volumes set, and the resampler full, by then */
static void hear(int n, float *l, float *r)
{
    hear_from(8, n, l, r);
}

static void lists(unsigned v2d, unsigned v3d, unsigned mp)
{
    g->regs[NV_PAPU_TVL2D] = v2d;
    g->regs[NV_PAPU_TVL3D] = v3d;
    g->regs[NV_PAPU_TVLMP] = mp;
}

#define ABOUT(x, db) HT_CHECK(fabsf((x) - (db)) < 0.35f)

int main(void)
{
    g_ram = calloc(1, RAM);
    for (uint32_t p = 0; p < 256; p++) {
        w32(SGE + p * 8, PCM + p * 4096);
    }
    for (uint32_t i = 0; i < 48000; i++) {
        const int16_t s = (int16_t)lrint(TONE * sin(2 * M_PI * 1000 * i / 48000.0));
        memcpy(g_ram + PCM + i * 2, &s, 2);
        memcpy(g_ram + PCM + 0x40000 + i * 4, &s, 2);
        memcpy(g_ram + PCM + 0x40000 + i * 4 + 2, &s, 2);
    }
    static NcVm vm;
    vm.phys = g_ram;
    vm.ram_size = RAM;
    nc_dev_apu_init(&vm);           /* its frames don't run: SECTL off */
    pthread_mutex_lock(&g_state->lock);
    g = g_state;
    g->regs[NV_PAPU_VPVADDR] = VOICES;
    mcpx_apu_vp_refresh_voice_cache(g, VOICES);
    g->regs[NV_PAPU_VPSGEADDR] = SGE;
    g->regs[NV_PAPU_FENADDR] = NOTIFY;
    g->regs[NV_PAPU_FECTL] = NV_PAPU_FECTL_FEMETHMODE_TRAPPED;     /* no idle reports */
    const int sub[4] = { 6, 8, 7, 9 };
    for (int i = 0; i < 4; i++) {
        g->vp.hrtf_submix[i] = (uint8_t)sub[i];
    }

    const int two[] = { 0, 1 }, five[] = { 6, 8, 7, 9, 10 }, sub51[] = { 2, 3 }, mp[] = { 31 };
    float l, r;
    for (int now = 1; now >= 0; now--) {
        g_apu_config.downmix = now != 0;
        fprintf(stderr, "%s\n", now ? "voices by their mixbins" : "voices at their largest volume");
        #define CASE(name) fprintf(stderr, "  %-34s left %6.1f dB, right %6.1f dB, peak %.0f\n", name, l, r, g_peak)

        voice(100, END, false, two, (float[]){ -6, -6 }, 2);
        lists(100, END, END);
        hear(300, &l, &r); CASE("2D, both sides at -6");
        ABOUT(l, -6); ABOUT(r, -6);

        voice(100, END, true, two, (float[]){ -6, -6 }, 2);
        hear(300, &l, &r); CASE("stereo music at -6");
        ABOUT(l, -6); ABOUT(r, -6);

        voice(100, END, false, two, (float[]){ -6, -64 }, 2);
        hear(300, &l, &r); CASE("2D, on the left");
        ABOUT(l, -6);
        if (now) HT_CHECK(r < -60); else ABOUT(r, -6);

        /* 3D (no filter), its reverb send at -3 dB: behind a wall, then not */
        voice(5, END, false, five, (float[]){ -30, -40, -30, -40, -3 }, 5);
        lists(END, 5, END);
        hear(300, &l, &r); CASE("3D behind a wall (-30), send -3");
        ABOUT(l, now ? -29.6f : -3);

        voice(100, END, true, sub51, (float[]){ -6, 0 }, 2);
        lists(100, END, END);
        hear(300, &l, &r); CASE("5.1: centre -6, subwoofer 0");
        ABOUT(l, now ? -9 : 0); ABOUT(r, now ? -9 : 0);

        /* a voice alone in another's submix, left on the 2D list */
        voice(100, END, false, mp, (float[]){ 0 }, 1);
        hear(300, &l, &r); CASE("a part of a submix");
        if (now) HT_CHECK(l < -60); else ABOUT(l, 0);

        /* a loud scene: eight at full volume */
        for (unsigned v = 0; v < 8; v++) {
            voice(100 + v, v < 7 ? 101 + v : END, false, two, (float[]){ -3, -3 }, 2);
        }
        hear(300, &l, &r); CASE("eight voices at -3");
        HT_CHECK(g_peak <= 32767.0f);
    }

    /* a volume that steps: no jump between two samples beyond the tone's own */
    g_apu_config.downmix = true;
    voice(100, END, false, two, (float[]){ -40, -40 }, 2);
    lists(100, END, END);
    hear(301, &l, &r);
    voice(100, END, false, two, (float[]){ 0, 0 }, 2);
    HT_CHECK(g->vp.filters[100].out_gain_set);
    hear_from(0, 1, &l, &r);
    HT_CHECK(l < -3);       /* on its way there */
    hear(300, &l, &r);
    ABOUT(l, 0);
    pthread_mutex_unlock(&g_state->lock);
    return ht_failures != 0;
}
