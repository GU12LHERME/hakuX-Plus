/*
 * hakuX HLE GPU — the NV2A fixed-function vertex stage as GLSL (pure). See
 * ffhw.h. The transform engine's fixed function, as NV_vertex_program's
 * documentation and the hardware tests describe it (LLE's generator read as
 * reference only):
 * - skinning blends the position and normal over model-view matrices 0..n-1
 *   (and their inverses), the last weight generated (1 - the others) in the
 *   "G" modes; without skinning the composite matrix includes model-view;
 * - lighting in eye space (both faces' with SET_LIGHT_TWO_SIDE_ENABLE), the registers D3D's products: light colours
 *   premultiplied by the material where its source is the material, the
 *   scene ambient (with the emission) and material emission registers
 *   reused for the vertex-colour sources;
 * - the composite matrix includes the viewport scale: x, y, z / w plus the
 *   viewport offset is the screen-space position a program leaves.
 */
#include <stdarg.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include "hw/xbox/hle/shader/ffhw.h"
#include "hw/xbox/hle/shader/vsh_z.h"

typedef struct Buf {
    char *p;
    size_t cap, len;
    bool overflow;
} Buf;

static void put(Buf *b, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(b->p + b->len, b->len < b->cap ? b->cap - b->len : 0, fmt, ap);
    va_end(ap);
    if (n < 0 || b->len + (size_t)n >= b->cap) {
        b->overflow = true;
        b->len = b->cap;
        return;
    }
    b->len += (size_t)n;
}

/* A colour source of SET_COLOR_MATERIAL: the material's (the register
 * already holds it: 1), the diffuse or the specular register. */
static const char *src_rgb(unsigned s)
{
    return s == 1 ? "v3.rgb" : s == 2 ? "v4.rgb" : "vec3(1.0)";
}

static void skinning(Buf *b, const HleFfhwKey *k)
{
    static const struct { uint8_t n, mix; } k_skin[7] = {
        { 0, 0 }, { 2, 1 }, { 2, 0 }, { 3, 1 }, { 3, 0 }, { 4, 1 }, { 4, 0 },
    };
    unsigned n = k->skin < 7 ? k_skin[k->skin].n : 0, mix = k->skin < 7 ? k_skin[k->skin].mix : 0;
    if (!n) {
        put(b, "    tPos = XF(pos, %d);\n"
               "    tN = XF(n4, %d).xyz;\n", HLE_FFHW_C_MODELVIEW, HLE_FFHW_C_INVMODELVIEW);
        return;
    }
    put(b, "    tPos = vec4(0.0);\n"
           "    tN = vec3(0.0);\n"
           "    float wn = 1.0, wi;\n");
    for (unsigned i = 0; i < n; i++) {
        if (mix && i == n - 1) {
            put(b, "    wi = wn;\n");
        } else {
            put(b, "    wi = v1.%c;\n", "xyzw"[i]);
            if (mix) {
                put(b, "    wn -= wi;\n");
            }
        }
        put(b, "    tPos += XF(pos, %u) * wi;\n"
               "    tN += XF(n4, %u).xyz * wi;\n", HLE_FFHW_C_MODELVIEW + 4 * i,
            HLE_FFHW_C_INVMODELVIEW + 4 * i);
    }
}

static void texgen(Buf *b, const HleFfhwKey *k)
{
    const char *view = k->texgen_inf ? "vec3(0.0, 0.0, 1.0)" : "normalize(tPos.xyz)";
    for (unsigned s = 0; s < 4; s++) {
        put(b, "    oT%u = v%u;\n", s, 9 + s);
        for (unsigned j = 0; j < 4; j++) {
            const unsigned g = k->texgen[s][j], plane = HLE_FFHW_C_TEXGEN + 4 * s + j;
            const char c = "xyzw"[j];
            if (g == HLE_FFHW_TG_EYE) {
                put(b, "    oT%u.%c = dot(c[%u], tPos);\n", s, c, plane);
            } else if (g == HLE_FFHW_TG_OBJECT) {
                put(b, "    oT%u.%c = dot(c[%u], pos);\n", s, c, plane);
            } else if (g == HLE_FFHW_TG_SPHERE && j < 2) {
                put(b, "    { vec3 r = reflect(%s, tN);\n"
                       "      oT%u.%c = r.%c / (2.0 * length(r + vec3(0.0, 0.0, 1.0))) + 0.5; }\n",
                    view, s, c, c);
            } else if (g == HLE_FFHW_TG_REFLECTION && j < 3) {
                put(b, "    oT%u.%c = reflect(%s, tN).%c;\n", s, c, view, c);
            } else if (g == HLE_FFHW_TG_NORMAL && j < 3) {
                put(b, "    oT%u.%c = tN.%c;\n", s, c, c);
            }
        }
        if (k->texmat & (1u << s)) {
            put(b, "    oT%u = XF(oT%u, %u);\n", s, s, HLE_FFHW_C_TEXMAT + 4 * s);
        }
    }
}

/* The part of a lit colour the lights don't make: the scene's ambient register
 * (D3D folds ambient * material ambient + emissive into it) where the emission
 * or the ambient source is the material, and the other one's vertex colour
 * times the emission register; with both from the vertex, the emission
 * source plus the ambient one times that register. */
static void unlit(Buf *b, const char *out, const uint8_t *src, unsigned amb, unsigned emi)
{
    char a[16];
    snprintf(a, sizeof(a), "c[%u].w", amb);
    const char *alpha = src[2] == 1 ? "v3.a" : src[2] == 2 ? "v4.a" : a;
    if (!src[0] || !src[1]) {
        put(b, "    %s = vec4(c[%u].rgb, %s);\n", out, amb, alpha);
        if (src[0] || src[1]) {
            put(b, "    %s.rgb += %s * c[%u].rgb;\n", out, src_rgb(src[0] ? src[0] : src[1]), emi);
        }
    } else {
        put(b, "    %s = vec4(%s + %s * c[%u].rgb, %s);\n", out, src_rgb(src[0]), src_rgb(src[1]), emi,
            alpha);
    }
}

/* One face's light: n its normal, the colours at c[col] .. c[col + 2], the
 * specular curve's (L, M, N) at c[par] ((x + L) / (M x + N), of the cosine
 * between the normal and the half vector: US 6,417,851) */
static void face_light(Buf *b, const char *n, const char *o0, const char *o1, const uint8_t *src,
                       unsigned col, unsigned par)
{
    put(b, "      if (lit) {\n"
           "        float nl = max(dot(%s, Ld), 0.0), nh = max(dot(%s, H), 0.0), pf = 0.0;\n"
           "        if (nl > 0.0 && nh > -c[%u].x) {\n"
           "          float de = c[%u].y * nh + c[%u].z;\n"
           "          pf = de == 0.0 ? 10000.0 : de > 0.0 ? clamp((nh + c[%u].x) / de, 0.0, 10000.0) : 0.0;\n"
           "        }\n"
           "        %s.rgb += %s * c[%u].rgb * att;\n"
           "        %s.rgb += %s * c[%u].rgb * (att * nl);\n"
           "        %s.rgb += %s * c[%u].rgb * (att * pf);\n"
           "      }\n", n, n, par, par, par, par, o0, src_rgb(src[1]), col, o0, src_rgb(src[2]), col + 1,
        o1, src_rgb(src[3]), col + 2);
}

/* The back faces' colours (oB0, oB1) too with two-sided lighting: lit with the
 * normal turned round, the back lights' colours and the back material; the
 * vertex colours stay the front ones. */
static void lighting(Buf *b, const HleFfhwKey *k)
{
    if (!k->lighting) {
        put(b, "    oD0 = v3;\n    oD1 = v4;\n");
        put(b, k->two_side ? "    oB0 = vec4(0.0, 0.0, 0.0, 1.0);\n    oB1 = vec4(0.0, 0.0, 0.0, 1.0);\n"
                           : "    oB0 = v7;\n    oB1 = v8;\n");
        return;
    }
    unlit(b, "oD0", k->src, HLE_FFHW_C_AMBIENT, HLE_FFHW_C_EMISSION);
    put(b, "    oD1 = vec4(0.0, 0.0, 0.0, v4.a);\n");
    if (k->two_side) {
        unlit(b, "oB0", k->bsrc, HLE_FFHW_C_BACK_AMBIENT, HLE_FFHW_C_BACK_EMISSION);
        put(b, "    oB1 = vec4(0.0, 0.0, 0.0, v4.a);\n");
    } else {
        put(b, "    oB0 = v7;\n    oB1 = v8;\n");
    }
    /* the direction to the eye, for a local viewer (else D3D gives the
     * infinite lights' half vectors, and the local ones' is the light's) */
    if (k->local_eye) {
        put(b, "    vec3 eyeV = normalize(c[%u].xyz / c[%u].w - tPos.xyz / tPos.w);\n",
            HLE_FFHW_C_EYE, HLE_FFHW_C_EYE);
    } else {
        put(b, "    vec3 eyeV = vec3(0.0);\n");
    }
    for (unsigned i = 0; i < 8; i++) {
        const unsigned t = k->light[i], L = HLE_FFHW_C_LIGHTS + HLE_FFHW_LIGHT_VEC4 * i;
        if (!t) {
            continue;
        }
        put(b, "    { /* light %u */\n"
               "      float att = 1.0;\n"
               "      bool lit = true;\n", i);
        if (t == 1) {
            put(b, "      vec3 Ld = normalize(c[%u].xyz);\n", L + HLE_FFHW_L_DIRECTION);
            if (k->local_eye) {
                put(b, "      vec3 H = normalize(Ld + eyeV);\n");
            } else {
                put(b, "      vec3 H = c[%u].xyz;\n", L + HLE_FFHW_L_HALF);
            }
        } else {
            put(b, "      vec3 Ld = c[%u].xyz - tPos.xyz / tPos.w;\n"
                   "      float d = length(Ld);\n"
                   "      lit = d <= c[%u].x;\n"
                   "      Ld = normalize(Ld);\n"
                   "      vec3 at = c[%u].xyz;\n"
                   /* (all of it 0: full light, as the console, and 0 of a colour 0) */
                   "      att = min(1.0 / (at.x + at.y * d + at.z * d * d), 1.0e20);\n"
                   "      vec3 H = normalize(Ld + eyeV);\n",
                L + HLE_FFHW_L_POSITION, L + HLE_FFHW_L_RANGE, L + HLE_FFHW_L_ATTENUATION);
            if (t == 3) {
                /* the spot: s = direction . L + w, 1 and up inside the inner
                 * cone, 0 and down outside the outer one; between, the falloff's
                 * (s + L) / (M s + N) (the same curve as the specular's) */
                put(b, "      float s = dot(c[%u].xyz, Ld) + c[%u].w;\n"
                       "      if (s <= 0.0) att = 0.0;\n"
                       "      else if (s < 1.0) {\n"
                       "        vec3 fo = c[%u].xyz;\n"
                       "        float de = fo.y * s + fo.z;\n"
                       "        att *= s <= -fo.x || de < 0.0 ? 0.0 : de == 0.0 ? 1.0e18 : "
                       "clamp((s + fo.x) / de, 0.0, 1.0);\n"
                       "      }\n",
                    L + HLE_FFHW_L_SPOT, L + HLE_FFHW_L_SPOT, L + HLE_FFHW_L_FALLOFF);
            }
        }
        face_light(b, "tN", "oD0", "oD1", k->src, L + HLE_FFHW_L_AMBIENT, HLE_FFHW_C_PARAMS);
        if (k->two_side) {
            face_light(b, "-tN", "oB0", "oB1", k->bsrc, HLE_FFHW_C_BACK_LIGHTS + 3 * i,
                       HLE_FFHW_C_BACK_PARAMS);
        }
        put(b, "    }\n");
    }
}

size_t hle_ffhw_glsl(const uint32_t *tokens, unsigned nslots, const HleVshKey *vk, char *buf,
                     size_t cap)
{
    if (!hle_ffhw_is(tokens, nslots)) {
        return 0;
    }
    HleFfhwKey k;
    memcpy(&k, tokens, sizeof(k));
    char body[24576];
    const bool rows = !vk->wbuf && !vk->zfree, zd = rows && vk->zrev;
    Buf b = { body, sizeof(body), 0, false };
    put(&b, "#define XF(v, b) vec4(dot((v), c[(b)]), dot((v), c[(b) + 1]), "
            "dot((v), c[(b) + 2]), dot((v), c[(b) + 3]))\n"
            "%s"
            "  {\n"
            "    vec4 pos = v0, n4 = vec4(v2.xyz, 0.0), tPos;\n"
            "    vec3 tN;\n", zd ? "  precise float zD, zM;\n" : rows ? "  float zM;\n" : "");
    skinning(&b, &k);
    if (k.normalize) {
        put(&b, "    tN = normalize(tN);\n");
    }
    texgen(&b, &k);
    lighting(&b, &k);
    if (!k.specular) {
        /* the lights' specular part is in the diffuse colour all the same
         * (a console's pictures: nxdk_pgraph_tests Lighting control NoSpec) */
        if (k.lighting) {
            put(&b, "    oD0.rgb += oD1.rgb;\n    oB0.rgb += oB1.rgb;\n");
        }
        put(&b, "    oD1 = vec4(0.0, 0.0, 0.0, 1.0);\n    oB1 = vec4(0.0, 0.0, 0.0, 1.0);\n");
    } else {
        if (!k.separate_spec) {
            if (k.lighting) {
                put(&b, "    oD0.rgb += oD1.rgb;\n    oB0.rgb += oB1.rgb;\n");
            }
            put(&b, "    oD1 = v4;\n");
            if (!k.two_side) {
                put(&b, "    oB1 = v8;\n");
            } else if (k.lighting) {
                put(&b, "    oB1 = v4;\n");
            }
        }
        if (!k.alpha_mat_spec) {
            put(&b, "    oD1.a = 1.0;\n    oB1.a = 1.0;\n");
        }
    }
    if (k.fog) {
        /* the fog coordinate by SET_FOG_GEN_MODE; the eye position's over
         * its w (1 under D3D's matrices), the specular alpha as it is */
        if (k.fog >= 2 && k.fog <= 4) {
            put(&b, "    vec3 fe = tPos.xyz / tPos.w;\n");
        }
        switch (k.fog - 1) {
        case 0: put(&b, "    oFog = vec4(v4.a);\n"); break;
        case 1: put(&b, "    oFog = vec4(length(fe));\n"); break;
        case 2: put(&b, "    oFog = vec4(dot(c[%u].xyz, fe) + c[%u].w);\n",
                    HLE_FFHW_C_FOGPLANE, HLE_FFHW_C_FOGPLANE); break;
        case 3: put(&b, "    oFog = vec4(abs(dot(c[%u].xyz, fe) + c[%u].w));\n",
                    HLE_FFHW_C_FOGPLANE, HLE_FFHW_C_FOGPLANE); break;
        default: put(&b, "    oFog = vec4(v5.x);\n"); break;
        }
    }
    if (k.points) {
        const unsigned p = HLE_FFHW_C_POINT;
        put(&b, "    { float de = length(tPos.xyz);\n"
                "      float pmin = min(c[%u].w, 63.875), pmax = min(c[%u].w + pmin, 63.875);\n"
                "      oPts.x = clamp((inversesqrt(c[%u].x + c[%u].y * de + c[%u].z * de * de) + "
                "c[%u].z) * c[%u].w + c[%u].w, pmin, pmax); }\n",
            p + 1, p, p, p, p, p + 1, p, p + 1);
    } else {
        put(&b, "    oPts.x = max(c[%u].w, 1.0);\n", HLE_FFHW_C_PARAMS);
    }
    /* screen space: the composite (viewport scale included) over w, plus the
     * viewport offset; w kept for the clip space (as RCC, its reciprocal's
     * magnitude clamped) */
    put(&b, "    vec4 sp = XF(%s, %u);\n"
            "    float aw = clamp(abs(sp.w), 5.421011e-20, 1.8446744e19);\n"
            "    float sw = sp.w < 0.0 ? -aw : aw;\n"
            "    oPos = vec4(sp.xyz / sw + c[%u].xyz, sw);\n",
        k.skin ? "tPos" : "pos", HLE_FFHW_C_COMPOSITE, HLE_FFHW_C_VPOFF);
    if (zd) {                               /* the rows' difference (vsh_z.h) */
        const char *p = k.skin ? "tPos" : "pos";
        const unsigned z = HLE_FFHW_C_COMPOSITE + 2, w = z + 1, o = HLE_FFHW_C_VPOFF;
        put(&b, HLE_VSHZ_K_GLSL("1.0", "c[%u].z"), o);
        put(&b, "    zD = ((%s.x * zd(zk, c[%u].x, c[%u].x) + %s.y * zd(zk, c[%u].y, c[%u].y)) +\n"
                "          %s.z * zd(zk, c[%u].z, c[%u].z)) + %s.w * zd(zk, c[%u].w, c[%u].w);\n",
            p, w, z, p, w, z, p, w, z, p, w, z);
    }
    if (rows) {
        put(&b, "    zM = dot(abs(%s), abs(c[%u]));\n", k.skin ? "tPos" : "pos", HLE_FFHW_C_COMPOSITE + 3);
    }
    put(&b, "  }\n"
            "#undef XF\n");
    if (b.overflow) {
        return 0;
    }
    return hle_vsh_glsl_wrap(vk, body, k.fog != 0, zd, buf, cap);
}
