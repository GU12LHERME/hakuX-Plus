/*
 * hakuX Plus: a voice's place in the stereo output, without the GP.
 *
 * The console's voices go to eight of the 32 mixbins each, at a volume for
 * each bin; the GP's program (DirectSound's) adds its effects and makes the
 * speakers' channels of the bins. Its program doesn't run by default, and
 * the VP's own mix stood for it: every voice in both ears at the largest of
 * its eight volumes. So a sound on the left played as loud on the right; a
 * 3D voice's reverb send (DirectSound gives every one of them mixbin 10, at
 * the room's volume, which what stands between it and the listener and the
 * front and back volumes don't lower) stood for its volume whenever it was
 * the larger, muffled sounds as loud as clear ones; a 5.1 stream's
 * subwoofer played as loud as its voices, in the right ear alone; and a
 * voice's part in another's submix counted as its own.
 *
 * Here the bins DirectSound names (dsound.h's DSMIXBIN) go where the
 * speakers are: front, back and crosstalk bins to their side, the centre to
 * both at -3 dB. A voice's own bins on one side carry the same samples, so
 * their volumes add as energies (a sound going from front to back keeps its
 * level). The subwoofer and the sends count only as far as below.
 */
#ifndef HAKUX_APU_VP_DOWNMIX_H
#define HAKUX_APU_VP_DOWNMIX_H

#include <math.h>
#include <stdbool.h>
#include <string.h>

enum {
    MIXBIN_FRONT_LEFT, MIXBIN_FRONT_RIGHT, MIXBIN_CENTER, MIXBIN_LFE,
    MIXBIN_BACK_LEFT, MIXBIN_BACK_RIGHT,
    MIXBIN_XTLK_FRONT_LEFT, MIXBIN_XTLK_FRONT_RIGHT, MIXBIN_XTLK_BACK_LEFT, MIXBIN_XTLK_BACK_RIGHT,
    MIXBIN_I3DL2, MIXBIN_FXSEND_0,
    MIXBIN_SUBMIX = 31,
};

/* A 3D voice's HRTF output has an ear in each channel: the one of the bin */
static inline int vp_bin_ear(int bin)
{
    return bin == MIXBIN_FRONT_RIGHT || bin == MIXBIN_BACK_RIGHT || bin == MIXBIN_XTLK_FRONT_RIGHT ||
           bin == MIXBIN_XTLK_BACK_RIGHT;
}

/* m[out][in]: the gain of the voice's sample channel `in` in the output's
 * left (0) and right (1). bin, g: its eight mixbins and their volumes
 * (linear; 0 for a bin that isn't its output). stereo: its samples are two
 * channels, going to the bins in turn; otherwise one (in both, or an ear in
 * each: channel 0 the left's, 1 the right's). */
static inline void vp_downmix(const int bin[8], const float g[8], bool stereo, float m[2][2])
{
    float e[2][2] = { { 0 } };      /* energies, [out][in] */
    float send[2] = { 0 }, lfe[2] = { 0 };
    for (int b = 0; b < 8; b++) {
        const float p = g[b] * g[b];
        const int in = stereo ? b & 1 : 0;
        /* the back channels of a stream are sounds of their own over the
         * front's: -3 dB, as any player folds 5.1 down */
        const float back = stereo ? 0.5f * p : p;
        switch (bin[b]) {
        case MIXBIN_FRONT_LEFT: case MIXBIN_XTLK_FRONT_LEFT: e[0][in] += p; break;
        case MIXBIN_FRONT_RIGHT: case MIXBIN_XTLK_FRONT_RIGHT: e[1][in] += p; break;
        case MIXBIN_BACK_LEFT: case MIXBIN_XTLK_BACK_LEFT: e[0][in] += back; break;
        case MIXBIN_BACK_RIGHT: case MIXBIN_XTLK_BACK_RIGHT: e[1][in] += back; break;
        case MIXBIN_CENTER: e[0][in] += 0.5f * p; e[1][in] += 0.5f * p; break;
        case MIXBIN_LFE: lfe[in] = fmaxf(lfe[in], p); break;
        case MIXBIN_I3DL2: break;   /* the reverb's: none without the GP */
        case MIXBIN_SUBMIX: break;  /* another voice plays it (multipass) */
        default: send[in] = fmaxf(send[in], p); break;
        }
    }
    /* A title's own effects (the FXSEND bins): a voice that goes to the
     * speakers through one alone is heard as it goes in, one that also goes
     * there itself a little louder (-6 dB of the send). The subwoofer of a
     * voice with nothing else: as it is. */
    const float direct = e[0][0] + e[0][1] + e[1][0] + e[1][1];
    const float sent = send[0] + send[1];
    const float k = direct > 0.0f ? 0.25f : 1.0f;
    for (int in = 0; in < 2; in++) {
        const float x = k * send[in] + (direct > 0.0f || sent > 0.0f ? 0.0f : lfe[in]);
        if (stereo) {
            e[in][in] += x;
        } else if (!in) {
            e[0][0] += x;
            e[1][0] += x;
        }
    }
    if (stereo) {
        for (int out = 0; out < 2; out++) {
            m[out][0] = sqrtf(e[out][0]);
            m[out][1] = sqrtf(e[out][1]);
        }
    } else {
        m[0][0] = sqrtf(e[0][0]);
        m[1][1] = sqrtf(e[1][0]);
        m[0][1] = m[1][0] = 0.0f;
    }
}

/* n samples of `in` into `out` at gains going from m0 to m1: the console's
 * volumes are targets its voices move to (NV_PAVS_VOICE_TAR_VOL*), a step
 * clicks. */
static inline void vp_downmix_add(float (*out)[2], float (*in)[2], int n, float m0[2][2], float m1[2][2])
{
    const float r = 1.0f / (float)n;
    const float d00 = (m1[0][0] - m0[0][0]) * r, d01 = (m1[0][1] - m0[0][1]) * r;
    const float d10 = (m1[1][0] - m0[1][0]) * r, d11 = (m1[1][1] - m0[1][1]) * r;
    for (int i = 0; i < n; i++) {
        const float t = (float)(i + 1);
        out[i][0] += (m0[0][0] + d00 * t) * in[i][0] + (m0[0][1] + d01 * t) * in[i][1];
        out[i][1] += (m0[1][0] + d10 * t) * in[i][0] + (m0[1][1] + d11 * t) * in[i][1];
    }
}

/* The sum of the voices to the output's range: as it is up to 0.75, bent
 * towards 1 above it, where it was cut flat (a crackle on loud scenes). */
static inline float vp_soft_limit(float x)
{
    const float knee = 0.75f, a = fabsf(x);
    if (a <= knee) {
        return x;
    }
    const float t = (a - knee) / (1.0f - knee);
    return copysignf(knee + (1.0f - knee) * (t / (1.0f + t)), x);
}

#endif
