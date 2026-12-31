/* hakuX HLE GPU (hakuX Plus) — see zproj.h. Pure. */
#include "hw/xbox/hle/shader/zproj.h"

#include <math.h>
#include <string.h>

#define GRAINS 6.0                      /* a matrix product's sums: a few of their last places */
#define EPS 5.9604644775390625e-8       /* 2^-24: half a float's last place at 1.0 */

void hle_zproj_init(HleZProj *p)
{
    memset(p, 0, sizeof(*p));
    p->cur = -1;
}

static double num(HleVshZRef r, const float (*c)[4])
{
    return r.sign ? r.sign * (r.reg == 255 ? 1.0 : (double)c[r.reg][r.comp & 3]) : 0.0;
}

/* The last place a number was rounded at: what a sum of larger ones that
 * cancelled leaves in the bits below is zeros */
static double grain(double v)
{
    const float f = (float)v;
    uint32_t b;
    memcpy(&b, &f, 4);
    const int e = (int)((b >> 23) & 0xFF);
    if (!e || e == 0xFF) {
        return 0.0;
    }
    int tz = 0;
    for (uint32_t m = (b & 0x7FFFFF) | 0x800000; !(m & 1); m >>= 1) {
        tz++;
    }
    return ldexp(1.0, e - 150 + tz);
}

bool hle_zproj_solid(const HleVshZRows *r, const float (*c)[4])
{
    for (unsigned i = 0; i < r->n; i++) {
        if (!r->row[i].one && num(r->row[i].w, c) != 0.0) {
            return true;
        }
    }
    return r->some;
}

static void give(const HleZProj *p, double t, float out[4])
{
    const HleZProjEnt *e = &p->e[p->cur];
    out[0] = (float)e->x;
    out[1] = (float)e->y;
    out[2] = (float)t;
    out[3] = 0.0f;
}

void hle_zproj_draw(HleZProj *p, const HleVshZRows *r, const float (*c)[4], double depth_max, float out[4])
{
    out[0] = out[1] = out[3] = 0.0f;
    out[2] = -1.0f;
    if (!r || !r->n) {
        if (p->cur >= 0) {
            const HleZProjEnt *e = &p->e[p->cur];
            give(p, 2.0 * fmax(e->tol, e->tol_now), out);
        }
        return;
    }
    double wz = 0.0, ww = 0.0, big = 0.0, z1 = 0.0, w1 = 0.0;
    for (unsigned i = 0; i < r->n; i++) {
        const double z = num(r->row[i].z, c), w = num(r->row[i].w, c);
        if (!isfinite(z) || !isfinite(w)) {
            return;
        }
        if (r->row[i].one) {
            z1 += z;
            w1 += w;
            continue;
        }
        wz += w * z;
        ww += w * w;
        big = fmax(big, fabs(z));
    }
    const double s = num(r->scale[0], c) * num(r->scale[1], c) / depth_max, off = num(r->offset, c) / depth_max;
    if (!(ww > 0.0) || !isfinite(s) || !isfinite(off) || s == 0.0) {
        return;                         /* no perspective */
    }
    /* Z's row is W's times a number (not a mirror's tilted near plane, ...) */
    const double a = wz / ww;
    for (unsigned i = 0; i < r->n; i++) {
        if (!r->row[i].one && fabs(num(r->row[i].z, c) - a * num(r->row[i].w, c)) > 12.0 * EPS * big) {
            return;
        }
    }
    const double x = 1.0 - s * a, y = s * (a * w1 - z1), sa = fabs(s * a);
    if (!isfinite(x) || !isfinite(y) || y == 0.0) {
        return;
    }
    /* the last place a sum was rounded at shows in either row's number, by
     * chance too fine in one or too coarse: the coarser one's till enough
     * draws have shown how far they stray */
    const double gw = grain(w1), gz = grain(z1) / fabs(a), eps = 4.0 * EPS * sa * fabs(w1);
    const double fine = sa * GRAINS * fmin(gw, gz) + eps, coarse = sa * GRAINS * fmax(gw, gz) + eps;
    int best = -1;
    double bd = 0.0, by = 0.0;
    for (unsigned i = 0; i < p->n; i++) {
        const HleZProjEnt *e = &p->e[i];
        /* with its A: this draw's own is rounded, times a distance that may be large */
        const double ye = (1.0 - e->x) * w1 - s * z1;
        const double t = fmin(fmax(e->total < 256 ? coarse : fine, fmax(e->tol, e->tol_now)), 0.25 * fabs(e->y));
        const double d = fabs(ye - e->y);
        /* two that both fit: the one more was drawn with (the other is a
         * rounding that went past its bound once) */
        if (fabs(x - e->x) <= 4.0 * EPS && d <= t && (best < 0 || e->total > p->e[best].total)) {
            best = (int)i;
            bd = d;
            by = ye;
        }
    }
    if (best < 0) {
        if (p->n < HLE_ZPROJ_MAX) {
            best = (int)p->n++;
        } else {
            best = 0;
            for (unsigned i = 1; i < p->n; i++) {
                if (p->e[i].used < p->e[best].used) {
                    best = (int)i;
                }
            }
        }
        p->e[best] = (HleZProjEnt){ .x = x, .y = y };
        by = y;
    }
    HleZProjEnt *e = &p->e[best];
    p->cur = best;
    e->used = p->frame;
    e->tol_now = fmax(e->tol_now, 3.0 * bd);
    e->sx += x - e->x;
    e->sy += by - e->y;
    e->n++;
    e->total++;
    give(p, bd + fine, out);
    /* the program's own offset is no rounding: it stays */
    out[0] = (float)(e->x - off);
}

void hle_zproj_frame(HleZProj *p)
{
    for (unsigned i = 0; i < p->n; i++) {
        HleZProjEnt *e = &p->e[i];
        if (!e->n) {
            continue;
        }
        if (e->n >= 4 && e->tuned < 8) {    /* the first frames: nearer the true one */
            e->x += e->sx / e->n;
            e->y += e->sy / e->n;
            e->tuned++;
        }
        e->tol = fmax(e->tol_now, 0.95 * e->tol);
        e->tol_now = e->sx = e->sy = 0.0;
        e->n = 0;
    }
    p->frame++;
}
