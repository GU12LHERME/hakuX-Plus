/* A city's meshes, each with its own matrix rounded as a game's CPU rounds
 * it: the depth of a point two meshes share (shader/zproj.h). */
#include "hle_test.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "hw/xbox/hle/shader/zproj.h"

#define S 16777215.0
typedef float M[4][4];

static uint32_t g_seed = 1;
static double rnd(double a, double b)
{
    g_seed = g_seed * 1664525u + 1013904223u;
    return a + (b - a) * (g_seed >> 8) / 16777216.0;
}

static float fsum(float a, float b)
{
    volatile float r = a + b;
    return r;
}

static float fmulf(float a, float b)
{
    volatile float r = a * b;
    return r;
}

static float dot4(const float *v, const float *c)
{
    float s = fmulf(v[0], c[0]);
    for (int k = 1; k < 4; k++) {
        s = fsum(s, fmulf(v[k], c[k]));
    }
    return s;
}

static void mul(M o, const M a, const M b)
{
    M r;
    for (int i = 0; i < 4; i++) {
        for (int j = 0; j < 4; j++) {
            const float c[4] = { b[0][j], b[1][j], b[2][j], b[3][j] };
            r[i][j] = dot4(a[i], c);
        }
    }
    memcpy(o, r, sizeof(M));
}

/* The camera's matrix: rows as D3D's (row vectors); depth times S if viewport */
static void camera(M o, const float eye[3], double yaw, double pitch, float n, float f, bool viewport, float ahead[3])
{
    const float cy = (float)cos(yaw), sy = (float)sin(yaw), cp = (float)cos(pitch), sp = (float)sin(pitch);
    const float ax[3][3] = { { cy, 0, -sy }, { -sy * sp, cp, -cy * sp }, { sy * cp, sp, cy * cp } };
    M v = { { 0 } }, p = { { 0 } }, t = { { 0 } };
    for (int j = 0; j < 3; j++) {
        for (int i = 0; i < 3; i++) {
            v[i][j] = ax[j][i];
        }
        v[3][j] = -fsum(fsum(fmulf(eye[0], ax[j][0]), fmulf(eye[1], ax[j][1])), fmulf(eye[2], ax[j][2]));
        ahead[j] = ax[2][j];
    }
    v[3][3] = 1;
    p[0][0] = 1.1f;
    p[1][1] = 1.5f;
    p[2][2] = f / (f - n);
    p[2][3] = 1;
    p[3][2] = -n * p[2][2];
    t[0][0] = 320;
    t[1][1] = -240;
    t[2][2] = viewport ? 16777215.0f : 1.0f;
    t[3][0] = 320;
    t[3][1] = 240;
    t[3][3] = 1;
    mul(o, v, p);
    mul(o, o, t);
}

static HleVshZRows rows(bool viewport)
{
    HleVshZRows r = { .n = 4, .scale = { { 1, 255, 0 }, { 1, 255, 0 } }, .offset = { 0, 255, 0 } };
    for (uint8_t i = 0; i < 4; i++) {
        r.row[i].z = (HleVshZRef){ 1, 98, i };
        r.row[i].w = (HleVshZRef){ 1, 99, i };
        r.row[i].one = i == 3;
    }
    if (!viewport) {
        r.scale[0] = (HleVshZRef){ 1, 58, 2 };
    }
    return r;
}

static float g_c[192][4];

/* As the vertex shader (vsh.c): depth steps from the far plane; raw as the rows have it */
static double shade(const float v[4], const float out[4], bool viewport, double *raw)
{
    const float w = dot4(v, g_c[99]);
    double z = 0.0, mag = 0.0;
    for (int i = 0; i < 4; i++) {
        z += (double)v[i] * ((double)g_c[99][i] - (double)g_c[98][i] * (viewport ? 1.0 / S : 1.0));
        mag += fabs((double)v[i] * (double)g_c[99][i]);
    }
    const float zc = fsum(fmulf(w, out[0]), out[1]);
    *raw = z / (double)w * S;
    return out[2] >= 0.0f && fabs(z - (double)zc) <= (double)out[2] + mag * 4.8e-7 ? (double)zc / (double)w * S : NAN;
}

static void city(float n, float f, double range, bool viewport, double was, double now)
{
    static HleZProj p;
    hle_zproj_init(&p);
    const HleVshZRows r = rows(viewport);
    g_c[58][2] = 16777215.0f;
    double worst = 0.0, worst_raw = 0.0, sum = 0.0, sum_raw = 0.0;
    unsigned cnt = 0, missed = 0;
    for (int fr = 0; fr < 200; fr++) {
        const float eye[3] = { (float)rnd(-range, range), (float)rnd(5, 80), (float)rnd(-range, range) };
        const double yaw = rnd(0, 6.283), pitch = rnd(-0.4, 0.2);
        M cam;
        float ahead[3];
        camera(cam, eye, yaw, pitch, n, f, viewport, ahead);
        for (int t = 0; t < 8; t++) {
            double d[2] = { 0 }, raw[2] = { 0 };
            for (int m = 0; m < 2; m++) {
                M world = { { 1, 0, 0, 0 }, { 0, 1, 0, 0 }, { 0, 0, 1, 0 }, { 0, 0, 0, 1 } }, all;
                float v[4] = { 0, 0, 0, 1 };
                for (int i = 0; i < 3; i++) {
                    const float at = eye[i] + ahead[i] * 50.0f;
                    world[3][i] = (float)nearbyint((double)at + rnd(-60, 60));
                    v[i] = at - world[3][i];
                }
                mul(all, world, cam);
                for (int i = 0; i < 4; i++) {
                    g_c[98][i] = all[i][2];
                    g_c[99][i] = all[i][3];
                }
                float out[4];
                hle_zproj_draw(&p, &r, (const float (*)[4])g_c, S, out);
                d[m] = shade(v, out, viewport, &raw[m]);
            }
            missed += isnan(d[0]) || isnan(d[1]);
            const double e = fabs(d[0] - d[1]), er = fabs(raw[0] - raw[1]);
            worst = fmax(worst, e);
            worst_raw = fmax(worst_raw, er);
            sum += e;
            sum_raw += er;
            cnt++;
        }
        hle_zproj_frame(&p);
    }
    printf("  near %g far %g, %g wide: %.1f steps (worst %.0f) -> %.2f (%.2f), %u projections\n", (double)n, (double)f,
           range, sum_raw / cnt, worst_raw, sum / cnt, worst, p.n);
    HT_CHECK(missed == 0);
    HT_CHECK(p.n == 1);
    HT_CHECK(sum_raw / cnt > was);
    HT_CHECK(sum / cnt < now);
}

static void test_city(void)
{
    city(0.1f, 10000.0f, 2500, true, 15, 0.1);      /* Ultimate Spider-Man's */
    city(0.1f, 10000.0f, 2500, false, 15, 0.1);
    city(1.0f, 5000.0f, 500, true, 3, 0.2);
    city(0.5f, 1000.0f, 10000, false, 50, 2.0);
}

/* What isn't one projection's rounding is left alone */
static void test_apart(void)
{
    static HleZProj p;
    hle_zproj_init(&p);
    const HleVshZRows r = rows(true);
    float out[4], ahead[3], first[4];
    const float eye[3] = { 3, 2, -5 };
    M m;
    hle_zproj_draw(&p, NULL, NULL, S, out);
    HT_CHECK(out[2] < 0.0f);                /* none seen yet */
#define ROWS() for (int i = 0; i < 4; i++) { g_c[98][i] = m[i][2]; g_c[99][i] = m[i][3]; }
    camera(m, eye, 0.3, 0.1, 0.1f, 1000.0f, true, ahead);
    ROWS();
    hle_zproj_draw(&p, &r, (const float (*)[4])g_c, S, first);
    HT_CHECK(hle_zproj_solid(&r, (const float (*)[4])g_c));
    HT_CHECK(first[2] >= 0.0f && fabsf(first[1] - 0.10001f) < 1e-5f && fabsf(first[0] + 1.0001e-4f) < 1e-7f);
    /* a decal's nearer near plane, and another scene's */
    camera(m, eye, 0.3, 0.1, 0.1002f, 1000.0f, true, ahead);
    ROWS();
    hle_zproj_draw(&p, &r, (const float (*)[4])g_c, S, out);
    HT_CHECK(p.n == 2 && out[1] > first[1]);
    camera(m, eye, 0.3, 0.1, 1.0f, 1000.0f, true, ahead);
    ROWS();
    hle_zproj_draw(&p, &r, (const float (*)[4])g_c, S, out);
    HT_CHECK(p.n == 3);
    /* rows not known: the last one's */
    hle_zproj_draw(&p, NULL, NULL, S, out);
    HT_CHECK(out[2] >= 0.0f && fabsf(out[1] - 1.001f) < 1e-3f);
    /* the depth moved by the viewport: that stays */
    HleVshZRows moved = r;
    moved.offset = (HleVshZRef){ 1, 59, 2 };
    g_c[59][2] = 167.0f;
    float base[4];
    hle_zproj_draw(&p, &r, (const float (*)[4])g_c, S, base);
    hle_zproj_draw(&p, &moved, (const float (*)[4])g_c, S, out);
    HT_CHECK(p.n == 3 && fabs(((double)base[0] - (double)out[0]) * S - 167.0) < 0.1);
    /* a near plane tilted to a mirror, no perspective, not a number */
    ROWS();
    g_c[98][0] += 300000.0f;
    hle_zproj_draw(&p, &r, (const float (*)[4])g_c, S, out);
    HT_CHECK(out[2] < 0.0f);
    ROWS();
    g_c[99][0] = g_c[99][1] = g_c[99][2] = 0.0f;
    g_c[99][3] = 1.0f;
    HT_CHECK(!hle_zproj_solid(&r, (const float (*)[4])g_c));
    HT_CHECK(!hle_zproj_solid(&(HleVshZRows){ 0 }, (const float (*)[4])g_c));
    HT_CHECK(hle_zproj_solid(&(HleVshZRows){ .some = true }, (const float (*)[4])g_c));
    hle_zproj_draw(&p, &r, (const float (*)[4])g_c, S, out);
    HT_CHECK(out[2] < 0.0f);
    ROWS();
    g_c[98][3] = NAN;
    hle_zproj_draw(&p, &r, (const float (*)[4])g_c, S, out);
    HT_CHECK(out[2] < 0.0f && p.n == 3);
#undef ROWS
}

int main(void)
{
    HT_RUN(test_city);
    HT_RUN(test_apart);
    HT_DONE();
}
