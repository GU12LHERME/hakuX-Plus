#include "hw/xbox/hle/shader/vsh.h"
#include "hw/xbox/hle/shader/vsh_z.h"
#include "hle_test.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char buf[65536];

/* Instructions from the nv2a_vsh_cpu disassembler tests (comment = meaning). */
static const uint32_t k_prog[][4] = {
    { 0x00000000, 0x0420061B, 0x083613FC, 0x5011F818 }, /* MOV oD0, v3 + RCP R1.w, R1.w */
    { 0x00000000, 0x00EC801B, 0x0836186C, 0x20702800 }, /* DP4 oPos.z, v0, c[100] */
    { 0x00000000, 0x0047401A, 0xC434186C, 0x2070E800 }, /* MUL oPos.xyz, R12.xyz, c[58].xyz */
    { 0x00000000, 0x0400001B, 0x083613FC, 0x2070F82C }, /* RCP oFog, v0.w */
    { 0x00000000, 0x01A00000, 0x0436106C, 0x20700FF8 }, /* ARL A0, R0.x */
    { 0x00000000, 0x006F20BF, 0x9C001456, 0x7C000002 }, /* ADD R0.xy, c[A0+121].zw, -c[A0+121].xy */
    { 0x00000000, 0x0240081B, 0x1436186C, 0x2F20F824 }, /* MUL R2, R1, c[0] + MOV oD1, v4 */
    { 0x00000000, 0x0087601B, 0xC400286C, 0x3070E801 }, /* MAD oPos.xyz, R12, R1.x, c[59] (final) */
};
#define NSLOTS (sizeof(k_prog) / sizeof(k_prog[0]))

static void dump(const char *name)
{
    const char *dir = getenv("HLE_TEST_DUMP");
    if (dir) {
        char path[512];
        snprintf(path, sizeof(path), "%s/%s.vert", dir, name);
        FILE *f = fopen(path, "wb");
        if (f) {
            fputs(buf, f);
            fclose(f);
        }
    }
}

static void test_program(void)
{
    HleVshKey k = { .in_mask = (1u << 0) | (1u << 3) | (1u << 4) };
    size_t n = hle_vsh_glsl(&k_prog[0][0], NSLOTS, &k, buf, sizeof(buf));
    HT_CHECK(n > 0 && n == strlen(buf));
    dump("vsh_program");
    HT_CHECK(strstr(buf, "layout(location = 0) in vec4 v0_in;") != NULL);
    HT_CHECK(strstr(buf, "layout(location = 3) in vec4 v3_in;") != NULL);
    HT_CHECK(strstr(buf, "layout(location = 1) in vec4") == NULL);
    /* registers the arrays do not feed read their current values */
    HT_CHECK(strstr(buf, "vec4 v1 = vcur[1];") != NULL);
    HT_CHECK(strstr(buf, "{ vec4 c[192]; vec4 vcur[16]; vec4 carry; vec4 proj; }") != NULL);
    /* paired MAC + ILU: both computed before either writes */
    HT_CHECK(strstr(buf, "vec4 m = v3.xyzw;\n    vec4 i = rcp4((R1.wwww).x);\n"
                         "    oD0.xyzw = m.xyzw;\n    R1.w = i.w;") != NULL);
    HT_CHECK(strstr(buf, "oPos.z = m.z;") != NULL);
    HT_CHECK(strstr(buf, "mulz(oPos.xyzz, c[58].xyzz)") != NULL);   /* R12 reads oPos */
    HT_CHECK(strstr(buf, "oFog.x = i.x;") != NULL);     /* the mask's first component */
    HT_CHECK(strstr(buf, "== 0x7F800000u ? 1.0e36 : clamp(oFog.x, -1.0e20, 1.0e20);") != NULL);
    HT_CHECK(strstr(buf, "A0 = int(floor(m.x + 1.0 / 1024.0));") != NULL);
    HT_CHECK(strstr(buf, "cr(A0 + 121).zwww") != NULL);
    HT_CHECK(strstr(buf, "-cr(A0 + 121).xyyy") != NULL);
    HT_CHECK(strstr(buf, "oD1.xyzw = ") != NULL);
    HT_CHECK(strstr(buf, "(mulz(oPos.xyzw, R1.xxxx) + c[59].xyzw)") != NULL);
    HT_CHECK(strstr(buf, "gl_Position") != NULL);
    HT_CHECK(strstr(buf, "flat out") == NULL);
    k.flat = 1;
    HT_CHECK(hle_vsh_glsl(&k_prog[0][0], NSLOTS, &k, buf, sizeof(buf)) > 0);
    HT_CHECK(strstr(buf, "layout(location = 0) flat out vec4 vDiffuse;") != NULL);
}

/* S32K attributes arrive as ivec4, CMP as one packed int */
static void test_attr_kinds(void)
{
    HleVshKey k = { .in_mask = 0x19, .int_mask = 0x08, .cmp_mask = 0x10 };
    HT_CHECK(hle_vsh_glsl(&k_prog[0][0], NSLOTS, &k, buf, sizeof(buf)) > 0);
    dump("vsh_kinds");
    HT_CHECK(strstr(buf, "layout(location = 0) in vec4 v0_in;") != NULL);
    HT_CHECK(strstr(buf, "layout(location = 3) in ivec4 v3_in;") != NULL);
    HT_CHECK(strstr(buf, "layout(location = 4) in uvec2 v4_in;") != NULL);
    HT_CHECK(strstr(buf, "int v4p = int(v4_in.x | (v4_in.y << 16u));") != NULL);
    HT_CHECK(strstr(buf, "vec4 v3 = vec4(v3_in);") != NULL);
    HT_CHECK(strstr(buf, "bitfieldExtract(v4p, 22, 10)") != NULL);
}

/* a program without a FINAL instruction is rejected */
static void test_no_final(void)
{
    HleVshKey k = { .in_mask = 1 };
    HT_CHECK(hle_vsh_glsl(&k_prog[0][0], NSLOTS - 1, &k, buf, sizeof(buf)) == 0);
}

/* stops at the FINAL instruction (trailing garbage ignored) */
static void test_stops_at_final(void)
{
    uint32_t t[NSLOTS + 1][4];
    memcpy(t, k_prog, sizeof(k_prog));
    memset(t[NSLOTS], 0xFF, sizeof(t[NSLOTS]));
    HleVshKey k = { .in_mask = 1 };
    size_t a = hle_vsh_glsl(&t[0][0], NSLOTS + 1, &k, buf, sizeof(buf));
    HT_CHECK(a > 0);
    HT_CHECK(strstr(buf, "slot 8") == NULL);
}

/* a program writing no oFog is not fogged: factor 1 under FOGTABLEMODE
 * NONE, distance 0 under the table modes (Halo's Bink movie quad) */
static void test_unwritten_fog(void)
{
    uint32_t t[NSLOTS][4];
    memcpy(t, k_prog, sizeof(k_prog));
    memset(t[3], 0, sizeof(t[3]));              /* RCP oFog -> NOP */
    HleVshKey k = { .in_mask = 1 };
    HT_CHECK(hle_vsh_glsl(&t[0][0], NSLOTS, &k, buf, sizeof(buf)) > 0);
    HT_CHECK(strstr(buf, "vFog = 1.0;") != NULL);
    HT_CHECK(strstr(buf, "oFog.x =") == NULL);
    k.fog_table = 1;
    HT_CHECK(hle_vsh_glsl(&t[0][0], NSLOTS, &k, buf, sizeof(buf)) > 0);
    HT_CHECK(strstr(buf, "vFog = carry.x;") != NULL);
}

/* a buffer too small fails instead of truncating */
static void test_overflow(void)
{
    HleVshKey k = { .in_mask = 1 };
    HT_CHECK(hle_vsh_glsl(&k_prog[0][0], NSLOTS, &k, buf, 512) == 0);
}

/* An instruction from its fields: MAC opcode mac of a, b, c and ILU opcode ilu
 * of c; the sources: type (1 R, 2 V, 3 C) << 8 | temporary, the four swizzle
 * components. out: oPos's mask from the MAC, r: R1's from the ILU. */
enum { XXXX = 0x00, WWWW = 0xFF, XYZW = 0x1B };
static void op(uint32_t *t, unsigned mac, unsigned ilu, unsigned cst, unsigned v, unsigned a, unsigned as,
               unsigned b, unsigned bs, unsigned c, unsigned cs, unsigned out, unsigned r)
{
    t[0] = 0;
    t[1] = ilu << 25 | mac << 21 | cst << 13 | v << 9 | as;
    t[2] = (a & 15) << 28 | (a >> 8) << 26 | bs << 17 | (b & 15) << 13 | (b >> 8) << 11 | cs << 2 | (c & 15) >> 2;
    t[3] = (c & 3u) << 30 | (c >> 8) << 28 | 7u << 20 | r << 16 | out << 12 | 1u << 11;
}

/* What the chip does with zeros, NaNs and -0 (vsh.c k_lib): the operations go through the helpers */
static void test_chip_ops(void)
{
    uint32_t t[2][4];
    HleVshKey k = { .in_mask = 1 };
    op(t[0], 3, 0, 97, 0, 0x200, XYZW, 0, 0, 0x300, XYZW, 15, 0);               /* ADD oPos, v0, c[97] */
    t[0][3] |= 1;
    HT_CHECK(hle_vsh_glsl(&t[0][0], 1, &k, buf, sizeof(buf)) > 0);
    HT_CHECK(strstr(buf, "(v0.xyzw + c[97].xyzw)") != NULL && strstr(buf, "addz") == NULL);
    HT_CHECK(strstr(buf, "ordz") == NULL && strstr(buf, "vec4 cr(") == NULL);
    op(t[1], 11, 0, 97, 0, 0x200, XYZW, 0x300, XYZW, 0, 0, 15, 0);              /* SLT */
    t[0][3] &= ~1u;
    t[1][3] |= 1;
    HT_CHECK(hle_vsh_glsl(&t[0][0], 2, &k, buf, sizeof(buf)) > 0);
    dump("vsh_chip_ops");
    HT_CHECK(strstr(buf, "addz(v0.xyzw, c[97].xyzw)") != NULL && strstr(buf, "slt4(v0.xyzw, c[97].xyzw)") != NULL);
    HT_CHECK(strstr(buf, "ivec4 ordz(") != NULL && strstr(buf, "vec4 dp4z(") == NULL);
}

/* The depth from the far plane (vsh_z.h): m4x4 oPos, v0, c[96] and D3D's
 * viewport after it, as the XDK assembles them */
static void test_zrev(void)
{
    uint32_t t[7][4];
    const unsigned V = 0x200, C = 0x300, R12 = 0x10C, R1 = 0x101;
    for (unsigned i = 0; i < 4; i++) {
        op(t[i], 7, 0, 96 + i, 0, V, XYZW, C, XYZW, 0, 0, 8 >> i, 0);           /* DP4 */
    }
    op(t[4], 2, 3, 58, 0, R12, XYZW, C, XYZW, R12, WWWW, 14, 8);                /* MUL + RCC R1.x, R12.w */
    op(t[5], 4, 0, 59, 0, R12, XYZW, R1, XXXX, C, XYZW, 14, 0);                 /* MAD */
    t[5][3] |= 1;
    HleVshZ z;
    HT_CHECK(hle_vsh_z(&t[0][0], 6, &z));
    HT_CHECK(z.ncap == 0 && z.narl == 0);
    HT_CHECK(!strcmp(z.scale, "c[58].z") && !strcmp(z.offset, "c[59].z"));
    HT_CHECK(!strcmp(z.expr, "((((v0.x * zd(zk, c[99].x, c[98].x)) + (v0.y * zd(zk, c[99].y, c[98].y))) + "
                             "(v0.z * zd(zk, c[99].z, c[98].z))) + (v0.w * zd(zk, c[99].w, c[98].w)))"));
    HT_CHECK(z.rows.n == 4 && z.rows.scale[0].reg == 58 && z.rows.scale[0].comp == 2 && z.rows.scale[1].reg == 255 &&
             z.rows.offset.reg == 59 && z.rows.offset.sign == 1);
    for (unsigned i = 0; i < 4; i++) {
        HT_CHECK(z.rows.row[i].z.reg == 98 && z.rows.row[i].z.comp == i && z.rows.row[i].z.sign == 1);
        HT_CHECK(z.rows.row[i].w.reg == 99 && z.rows.row[i].w.comp == i && z.rows.row[i].one == (i == 3));
    }
    HT_CHECK(!strcmp(z.mag, "abs(v0.x * c[99].x) + abs(v0.y * c[99].y) + abs(v0.z * c[99].z) + abs(v0.w * c[99].w)"));
    HleVshKey k = { .in_mask = 1, .zrev = 1 };
    HT_CHECK(hle_vsh_glsl(&t[0][0], 6, &k, buf, sizeof(buf)) > 0);
    dump("vsh_zrev");
    HT_CHECK(strstr(buf, "zc = w * proj.x + proj.y;") != NULL && strstr(buf, "proj.z + (abs(v0.x * c[99].x)") != NULL);
    HT_CHECK(strstr(buf, "float zd(vec3 k") != NULL);
    HT_CHECK(strstr(buf, "precise float zD = ((((v0.x") != NULL);
    HT_CHECK(strstr(buf, "(16777215.0 - oPos.z)") != NULL);
    k.zrev = 0;
    HT_CHECK(hle_vsh_glsl(&t[0][0], 6, &k, buf, sizeof(buf)) > 0);
    HT_CHECK(strstr(buf, "zD") == NULL && strstr(buf, "zd(") == NULL && strstr(buf, "16777215.0 -") == NULL);
    HT_CHECK(strstr(buf, "zc = w - (w * proj.x + proj.y);") != NULL);
    /* a vertex in perspective stays where it is, near a texel's centre too */
    HT_CHECK(strstr(buf, "if (proj.w > 0.0 && w != 1.0) {") != NULL);
    /* a w that isn't the one z was divided by: the depth the program left */
    t[5][3] &= ~1u;
    op(t[6], 1, 0, 60, 0, C, XYZW, 0, 0, 0, 0, 1, 0);                           /* MOV oPos.w, c[60].w */
    t[6][3] |= 1;
    HT_CHECK(!hle_vsh_z(&t[0][0], 7, &z));
    k.zrev = 1;
    HT_CHECK(hle_vsh_glsl(&t[0][0], 7, &k, buf, sizeof(buf)) > 0);
    HT_CHECK(strstr(buf, "zD") == NULL && strstr(buf, "(16777215.0 - oPos.z)") != NULL);
    HT_CHECK(strstr(buf, "proj.z + (abs(w) * 0.4)") != NULL);
}

int main(void)
{
    HT_RUN(test_program);
    HT_RUN(test_attr_kinds);
    HT_RUN(test_no_final);
    HT_RUN(test_stops_at_final);
    HT_RUN(test_unwritten_fog);
    HT_RUN(test_overflow);
    HT_RUN(test_chip_ops);
    HT_RUN(test_zrev);
    HT_DONE();
}
