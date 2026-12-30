/* Where the voices go in the stereo output (native/dev/apu/vp/downmix.h),
 * with the mixbins DirectSound gives them, and the output's bend. */
#include "hle_test.h"

#include <math.h>

#include "native/dev/apu/vp/downmix.h"

#define NEAR(a, b) HT_CHECK(fabsf((a) - (b)) < 1e-4f)
#define R2 0.70710678f

static void mix(const int *bins, const float *vols, int n, bool stereo, float m[2][2])
{
    int bin[8] = { 0 };
    float g[8] = { 0 };     /* an unused slot: bin 0 at no volume */
    for (int i = 0; i < n; i++) {
        bin[i] = bins[i];
        g[i] = vols[i];
    }
    vp_downmix(bin, g, stereo, m);
}

int main(void)
{
    float m[2][2];

    /* DirectSound's defaults: as they were */
    mix((int[]){ 0, 1 }, (float[]){ 0.5f, 0.5f }, 2, false, m);
    NEAR(m[0][0], 0.5f); NEAR(m[1][1], 0.5f); NEAR(m[0][1], 0.0f); NEAR(m[1][0], 0.0f);
    mix((int[]){ 0, 1 }, (float[]){ 0.5f, 0.5f }, 2, true, m);
    NEAR(m[0][0], 0.5f); NEAR(m[1][1], 0.5f); NEAR(m[0][1], 0.0f); NEAR(m[1][0], 0.0f);

    /* a voice panned left stays there */
    mix((int[]){ 0, 1 }, (float[]){ 1.0f, 0.0f }, 2, false, m);
    NEAR(m[0][0], 1.0f); NEAR(m[1][1], 0.0f);

    /* a 3D voice: its bins and its reverb send (6, 8, 7, 9, 10); behind
     * a wall, the send isn't its volume */
    const int v3d[] = { 6, 8, 7, 9, 10 };
    mix(v3d, (float[]){ 0.01f, 0.0f, 0.01f, 0.0f, 1.0f }, 5, false, m);
    NEAR(m[0][0], 0.01f); NEAR(m[1][1], 0.01f);
    /* from front to back at a constant power: a constant level */
    for (int i = 0; i <= 8; i++) {
        const float a = (float)i / 8.0f * 1.5707963f, f = cosf(a), b = sinf(a);
        mix(v3d, (float[]){ f, b, f, b, 0.3f }, 5, false, m);
        NEAR(m[0][0], 1.0f); NEAR(m[1][1], 1.0f);
    }
    /* silent but for the send: silent */
    mix(v3d, (float[]){ 0, 0, 0, 0, 1.0f }, 5, false, m);
    NEAR(m[0][0], 0.0f); NEAR(m[1][1], 0.0f);

    /* a 5.1 stream's three voices: the centre in both ears, no subwoofer in
     * the right one, the back at -3 dB on its sides */
    mix((int[]){ 2, 3 }, (float[]){ 1.0f, 1.0f }, 2, true, m);
    NEAR(m[0][0], R2); NEAR(m[1][0], R2); NEAR(m[0][1], 0.0f); NEAR(m[1][1], 0.0f);
    mix((int[]){ 4, 5 }, (float[]){ 1.0f, 1.0f }, 2, true, m);
    NEAR(m[0][0], R2); NEAR(m[1][1], R2); NEAR(m[0][1], 0.0f); NEAR(m[1][0], 0.0f);

    /* a voice to a title's own effect alone is heard, one to the speakers
     * too is at its volume but for a dB */
    mix((int[]){ 11 }, (float[]){ 0.5f }, 1, false, m);
    NEAR(m[0][0], 0.5f); NEAR(m[1][1], 0.5f);
    mix((int[]){ 11, 12 }, (float[]){ 0.5f, 0.25f }, 2, true, m);
    NEAR(m[0][0], 0.5f); NEAR(m[1][1], 0.25f); NEAR(m[0][1], 0.0f); NEAR(m[1][0], 0.0f);
    mix((int[]){ 0, 1, 11 }, (float[]){ 1.0f, 1.0f, 1.0f }, 3, false, m);
    HT_CHECK(m[0][0] > 1.0f && m[0][0] < 1.13f);
    /* its part in another voice's submix isn't its own */
    mix((int[]){ 31 }, (float[]){ 1.0f }, 1, false, m);
    NEAR(m[0][0], 0.0f); NEAR(m[1][1], 0.0f);
    /* the subwoofer alone too */
    mix((int[]){ 3 }, (float[]){ 0.5f }, 1, false, m);
    NEAR(m[0][0], 0.5f); NEAR(m[1][1], 0.5f);
    /* nothing: nothing */
    mix((int[]){ 0 }, (float[]){ 0.0f }, 1, true, m);
    NEAR(m[0][0], 0.0f); NEAR(m[1][1], 0.0f);

    /* the gains go from one frame's to the next's */
    float in[32][2], out[32][2] = { { 0 } }, a[2][2] = { { 0 } }, b[2][2] = { { 1.0f, 0 }, { 0, 0.5f } };
    for (int i = 0; i < 32; i++) {
        in[i][0] = in[i][1] = 1.0f;
    }
    vp_downmix_add(out, in, 32, a, b);
    NEAR(out[0][0], 1.0f / 32); NEAR(out[15][0], 0.5f); NEAR(out[31][0], 1.0f); NEAR(out[31][1], 0.5f);

    /* the bend: nothing below its knee, never over 1, never back */
    HT_CHECK(vp_soft_limit(0.5f) == 0.5f && vp_soft_limit(-0.75f) == -0.75f);
    float last = 0.0f;
    for (float x = 0.0f; x < 8.0f; x += 0.01f) {
        const float y = vp_soft_limit(x);
        HT_CHECK(y >= last && y <= 1.0f && y - last <= 0.0101f);
        NEAR(vp_soft_limit(-x), -y);
        last = y;
    }
    return ht_failures != 0;
}
