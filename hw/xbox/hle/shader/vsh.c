/*
 * hakuX HLE GPU — NV2A vertex program -> GLSL (pure). See vsh.h.
 *
 * Semantics follow NV_vertex_program1_1 plus the NV2A rules games rely on:
 * - a MAC and an ILU operation in one slot read their operands before
 *   either writes (both results are computed into temporaries first);
 * - MUL/MAD: a zero factor gives zero even against inf/NaN;
 * - RCP(0) = +inf, RCC clamps the magnitude to [2^-64, 2^64];
 * - R12 is oPos;
 * - the program leaves oPos in screen space (the XDK appends the viewport
 *   transform through c[-38]/c[-37]): the epilogue maps x/y back to NDC
 *   with the same mapping as pre-transformed vertices, divides z by the
 *   depth maximum and multiplies by w to undo the perspective divide.
 */
#include <stdarg.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include "hw/xbox/hle/shader/ff.h"
#include "hw/xbox/hle/shader/vsh.h"
#include "hw/xbox/hle/shader/vsh_z.h"
#include "hw/xbox/hle/shader/glsl_prune.h"
#include "subprojects/nv2a_vsh_cpu/src/nv2a_vsh_disassembler.h"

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

/* NV2A output register file: 0 oPos, 3 oD0, 4 oD1, 5 oFog, 6 oPts, 7 oB0,
 * 8 oB1, 9..12 oT0..oT3 (1, 2 unused). */
static const char *k_out[16] = {
    "oPos", "oUnused1", "oUnused2", "oD0", "oD1", "oFog", "oPts", "oB0", "oB1",
    "oT0", "oT1", "oT2", "oT3", "oUnused13", "oUnused14", "oUnused15",
};

static const char k_sw[4] = { 'x', 'y', 'z', 'w' };

static void mask_str(Nv2aVshWritemask m, char *s)
{
    unsigned v = (unsigned)m, n = 0;
    if (v & 8) s[n++] = 'x';
    if (v & 4) s[n++] = 'y';
    if (v & 2) s[n++] = 'z';
    if (v & 1) s[n++] = 'w';
    s[n] = 0;
}

static void in_str(Buf *b, const Nv2aVshInput *in)
{
    char reg[48];
    switch (in->type) {
    case NV2ART_TEMPORARY:
        snprintf(reg, sizeof(reg), in->index == 12 ? "oPos" : "R%u", in->index);
        break;
    case NV2ART_INPUT:
        snprintf(reg, sizeof(reg), "v%u", in->index & 15);
        break;
    case NV2ART_CONTEXT:
        if (in->is_relative) {
            snprintf(reg, sizeof(reg), "cr(A0 + %u)", in->index);
        } else {
            snprintf(reg, sizeof(reg), "c[%u]", in->index % 192);
        }
        break;
    default:
        snprintf(reg, sizeof(reg), "vec4(0.0)");
        break;
    }
    put(b, "%s%s.%c%c%c%c", in->is_negated ? "-" : "", reg, k_sw[in->swizzle[0] & 3],
        k_sw[in->swizzle[1] & 3], k_sw[in->swizzle[2] & 3], k_sw[in->swizzle[3] & 3]);
}

/* Result expression of one operation (vec4), operands already swizzled. cmp:
 * the program compares (SLT, SGE), so that the sign of a zero may tell. */
static void op_expr(Buf *b, const Nv2aVshOperation *o, bool cmp)
{
#define I(n) in_str(b, &o->inputs[n])
    switch (o->opcode) {
    case NV2AOP_MOV: I(0); break;
    case NV2AOP_MUL: put(b, "mulz("); I(0); put(b, ", "); I(1); put(b, ")"); break;
    case NV2AOP_ADD:
        put(b, cmp ? "addz(" : "("); I(0); put(b, cmp ? ", " : " + "); I(1); put(b, ")");
        break;
    case NV2AOP_MAD:
        put(b, "(mulz("); I(0); put(b, ", "); I(1); put(b, ") + "); I(2); put(b, ")");
        break;
    case NV2AOP_DP3: put(b, "dp3z("); I(0); put(b, ", "); I(1); put(b, ")"); break;
    case NV2AOP_DP4: put(b, "dp4z("); I(0); put(b, ", "); I(1); put(b, ")"); break;
    case NV2AOP_DPH: put(b, "dphz("); I(0); put(b, ", "); I(1); put(b, ")"); break;
    case NV2AOP_DST:
        put(b, "dst4("); I(0); put(b, ", "); I(1); put(b, ")");
        break;
    case NV2AOP_MIN: put(b, "min4("); I(0); put(b, ", "); I(1); put(b, ")"); break;
    case NV2AOP_MAX: put(b, "max4("); I(0); put(b, ", "); I(1); put(b, ")"); break;
    case NV2AOP_SLT: put(b, "slt4("); I(0); put(b, ", "); I(1); put(b, ")"); break;
    case NV2AOP_SGE: put(b, "sge4("); I(0); put(b, ", "); I(1); put(b, ")"); break;
    case NV2AOP_ARL: I(0); break;
    case NV2AOP_RCP: put(b, "rcp4(("); I(0); put(b, ").x)"); break;
    case NV2AOP_RCC: put(b, "rcc4(("); I(0); put(b, ").x)"); break;
    case NV2AOP_RSQ: put(b, "rsq4(("); I(0); put(b, ").x)"); break;
    case NV2AOP_EXP: put(b, "exp4(("); I(0); put(b, ").x)"); break;
    case NV2AOP_LOG: put(b, "log4(("); I(0); put(b, ").x)"); break;
    case NV2AOP_LIT: put(b, "lit4("); I(0); put(b, ")"); break;
    default:         put(b, "vec4(0.0)"); break;
    }
#undef I
}

/* fogw: set when the program writes oFog */
static void out_write(Buf *b, const Nv2aVshOutput *o, const char *val, bool *fogw)
{
    char m[5];
    mask_str(o->writemask, m);
    switch (o->type) {
    case NV2ART_TEMPORARY:
        if (m[0]) {
            if (o->index == 12) {
                put(b, "    oPos.%s = %s.%s;\n", m, val, m);
            } else {
                put(b, "    R%u.%s = %s.%s;\n", o->index % 12, m, val, m);
            }
        }
        break;
    case NV2ART_OUTPUT:
        if (m[0] && (o->index & 15) == 5) {
            /* oFog: the fog coordinate is the result's first component,
             * whatever the mask (an assembler's ".zw" source is zwww: its z;
             * a console's pictures, nxdk_pgraph_tests Fog coord vec4) */
            *fogw = true;
            put(b, "    oFog.x = %s.x;\n", val);
        } else if (m[0]) {
            put(b, "    %s.%s = %s.%s;\n", k_out[o->index & 15], m, val, m);
        }
        break;
    case NV2ART_ADDRESS:
        /* ARL floors, but an index the program computes as a whole number
         * (a bone's, from a byte attribute times 765: i / 255 * 765) can land
         * a rounding error below it here where the NV2A lands on it: floored,
         * the vertex took the bone's previous matrix row, and Azurik's model
         * threw a few of its vertices into the ground. A bias far above fp32's
         * error at these magnitudes, far below an intended fraction's. */
        put(b, "    A0 = int(floor(%s.x + 1.0 / 1024.0));\n", val);
        break;
    default:                            /* CONTEXT writes: state programs only */
        break;
    }
}

/* The operations as the chip has them, by abaire's tests on one
 * (nxdk_low_level_nv2a_tests, vsh_tests): zero times anything is zero, in the
 * dot products too (RCP of 0 against a matrix's 0 left a NaN, and the vertex
 * was gone); comparisons go by the bits, -0 under +0 and a NaN past the
 * infinities; RCP and RCC don't round up (Brothers in Arms: xemu's #1096); a
 * constant A0 picks past the 192 reads as zeros; EXPP and LOGP give the exact
 * power and mantissa; LIT's power 0 is 1.0 whatever N.H is. */
static const char k_lib[] =
    "vec4 mulz(vec4 a, vec4 b) {\n"
    "  vec4 r = a * b;\n"
    "  vec4 z = vec4(equal(a, vec4(0.0))) + vec4(equal(b, vec4(0.0)));\n"
    "  return mix(r, vec4(0.0), greaterThan(z, vec4(0.0)));\n"
    "}\n"
    "vec4 addz(vec4 a, vec4 b) {\n"            /* -0 + -0 is +0 (where a comparison may see it) */
    "  vec4 r = a + b;\n"
    "  return mix(r, vec4(0.0), equal(floatBitsToUint(r), uvec4(0x80000000u)));\n"
    "}\n"
    /* a dot product d of a and b that came out NaN, once more without the
     * products with a zero; -0 is +0 */
    "float dotz(float d, vec4 a, vec4 b) {\n"
    "  if ((floatBitsToUint(d) & 0x7FFFFFFFu) > 0x7F800000u) {\n"
    "    vec4 p = mulz(a, b);\n"
    "    d = p.x + p.y + p.z + p.w;\n"
    "  }\n"
    "  return floatBitsToUint(d) == 0x80000000u ? 0.0 : d;\n"
    "}\n"
    "vec4 dp3z(vec4 a, vec4 b) { return vec4(dotz(dot(a.xyz, b.xyz), vec4(a.xyz, 0.0), vec4(b.xyz, 0.0))); }\n"
    "vec4 dp4z(vec4 a, vec4 b) { return vec4(dotz(dot(a, b), a, b)); }\n"
    "vec4 dphz(vec4 a, vec4 b) { return vec4(dotz(dot(a.xyz, b.xyz), vec4(a.xyz, 0.0), vec4(b.xyz, 0.0)) + b.w); }\n"
    "ivec4 ordz(vec4 v) { ivec4 i = floatBitsToInt(v); return i ^ ((i >> 31) & 0x7FFFFFFF); }\n"
    "vec4 slt4(vec4 a, vec4 b) { return vec4(lessThan(ordz(a), ordz(b))); }\n"
    "vec4 sge4(vec4 a, vec4 b) { return vec4(greaterThanEqual(ordz(a), ordz(b))); }\n"
    "vec4 min4(vec4 a, vec4 b) { return mix(b, a, lessThan(ordz(a), ordz(b))); }\n"
    "vec4 max4(vec4 a, vec4 b) { return mix(a, b, lessThan(ordz(a), ordz(b))); }\n"
    "vec4 cr(int i) { vec4 v = c[clamp(i, 0, 191)]; return i >= 0 && i < 192 ? v : vec4(0.0); }\n"
    "vec4 dst4(vec4 a, vec4 b) { return vec4(1.0, a.y == 0.0 || b.y == 0.0 ? 0.0 : a.y * b.y, a.z, b.w); }\n"
    /* 1 / x: by how many of its last places r is over it (r * x - 1, exact in
     * halves of 12 bits), and off with them; the chip's own comes out
     * another one short when it would be exact to a tenth of one */
    "float rcpz(float x) {\n"
    "  if (x == 0.0) return uintBitsToFloat((floatBitsToUint(x) & 0x80000000u) | 0x7F800000u);\n"
    "  precise float r = 1.0 / x;\n"
    "  uint b = floatBitsToUint(r) & 0x7FFFFFFFu;\n"
    "  if (b < 0x00800000u || b >= 0x7F000000u) return r;\n"
    "  precise float xh = uintBitsToFloat(floatBitsToUint(x) & 0xFFFFF000u);\n"
    "  precise float rh = uintBitsToFloat(floatBitsToUint(r) & 0xFFFFF000u);\n"
    "  precise float xl = x - xh, rl = r - rh;\n"
    "  precise float e = ((rh * xh - 1.0) + (rh * xl + rl * xh)) + rl * xl;\n"
    "  if (e == 0.0) return r;\n"
    "  float over = e * uintBitsToFloat((b & 0x007FFFFFu) | 0x3F800000u) * 8388608.0;\n"
    "  return uintBitsToFloat(uint(int(floatBitsToUint(r)) - int(ceil(over + 0.1))));\n"
    "}\n"
    "vec4 rcp4(float x) { return vec4(rcpz(x)); }\n"
    "vec4 rcc4(float x) {\n"
    "  float m = clamp(abs(rcpz(x)), uintBitsToFloat(0x1F800000u), uintBitsToFloat(0x5F800000u));\n"
    "  return vec4((floatBitsToUint(x) & 0x80000000u) != 0u ? -m : m);\n"
    "}\n"
    "vec4 rsq4(float x) {\n"
    "  float a = abs(x);\n"
    "  return vec4(a == 0.0 ? uintBitsToFloat(0x7F800000u) : inversesqrt(a));\n"
    "}\n"
    "vec4 exp4(float x) {\n"
    "  if (x < 0.0 && x > -1.1920928955078125e-7) return vec4(1.0);\n"
    "  float f = floor(x);\n"
    "  return vec4(uintBitsToFloat(uint(int(clamp(f, -127.0, 128.0)) + 127) << 23),\n"
    "              abs(x) < 8388608.0 ? x - f : 0.0, exp2(x), 1.0);\n"
    "}\n"
    "vec4 log4(float x) {\n"
    "  uint b = floatBitsToUint(x) & 0x7FFFFFFFu;\n"
    "  if (b < 0x00800000u) return vec4(-uintBitsToFloat(0x7F800000u), 1.0,\n"
    "                                   -uintBitsToFloat(0x7F800000u), 1.0);\n"
    "  if (b >= 0x7F800000u) return vec4(uintBitsToFloat(b), 1.0, uintBitsToFloat(b), 1.0);\n"
    "  float e = float(int(b >> 23) - 127), m = uintBitsToFloat((b & 0x007FFFFFu) | 0x3F800000u);\n"
    "  return vec4(e, m, e + log2(m), 1.0);\n"
    "}\n"
    "vec4 lit4(vec4 s) {\n"
    "  float x = max(s.x, 0.0), y = max(s.y, 0.0), w = clamp(s.w, -128.0, 128.0), z = 1.0;\n"
    "  if (abs(w) >= 1.17549435e-38) {\n"
    "    z = y > 0.0 ? exp2(w * log2(y)) : w > 0.0 ? 0.0 : uintBitsToFloat(0x7F800000u);\n"
    "  }\n"
    "  return vec4(1.0, x, x > 0.0 ? z : 0.0, 1.0);\n"
    "}\n";

/* The declarations and main's start: the inputs (v0..v15, current values
 * for registers no array feeds), the outputs, the registers. */
static void head(Buf *bp, const HleVshKey *k)
{
    Buf b = *bp;
    const char *interp = k->flat ? "flat " : "";
    put(&b, "#version 450\n%s", hle_push_glsl());
    put(&b, "layout(set = 1, binding = 0, std140) uniform VshConst { vec4 c[192]; "
            "vec4 vcur[16]; vec4 carry; vec4 proj; };\n"
            "invariant gl_Position;\n");
    for (unsigned i = 0; i < 16; i++) {
        if (k->in_mask & (1u << i)) {
            put(&b, "layout(location = %u) in %s v%u_in;\n", i,
                (k->cmp_mask >> i) & 1 ? "uvec2" : (k->int_mask >> i) & 1 ? "ivec4" : "vec4", i);
        }
    }
    put(&b, "layout(location = 0) %sout vec4 vDiffuse;\n"
            "layout(location = 1) %sout vec4 vSpecular;\n"
            "layout(location = 2) out vec4 vTex0;\n"
            "layout(location = 3) out vec4 vTex1;\n"
            "layout(location = 4) out vec4 vTex2;\n"
            "layout(location = 5) out vec4 vTex3;\n"
            "layout(location = 6) out float vFog;\n"
            "layout(location = 7) %sout vec4 vBack0;\n"
            "layout(location = 8) %sout vec4 vBack1;\n", interp, interp, interp, interp);
    if (k->wbuf) {      /* W-buffering: perspective-correct w for the depth */
        put(&b, "layout(location = 9) out float vW;\n");
    }
    put(&b, "%s%s", k_lib, k->zrev ? HLE_VSHZ_LIB_GLSL : "");
    put(&b, "void main() {\n");
    for (unsigned i = 0; i < 16; i++) {
        if (k->in_mask & (1u << i) && (k->cmp_mask >> i) & 1) {
            /* fetched as two 16-bit halves: the dword is often only 2-byte aligned */
            put(&b, "  int v%up = int(v%u_in.x | (v%u_in.y << 16u));\n"
                    "  vec4 v%u = vec4(vec3(bitfieldExtract(v%up, 0, 11), "
                    "bitfieldExtract(v%up, 11, 11), bitfieldExtract(v%up, 22, 10)) / "
                    "vec3(1023.0, 1023.0, 511.0), 1.0);\n", i, i, i, i, i, i, i);
        } else if (k->in_mask & (1u << i)) {
            put(&b, "  vec4 v%u = vec4(v%u_in);\n", i, i);
        } else {
            /* not in the arrays: the NV2A reads the register's current value
             * (SET_VERTEX_DATA*: Halo's decals take their tint and fade from
             * SetVertexDataColor(9)) */
            put(&b, "  vec4 v%u = vcur[%u];\n", i, i);
        }
    }
    put(&b, "  int A0 = 0;\n"
            "  vec4 R0 = vec4(0.0), R1 = vec4(0.0), R2 = vec4(0.0), R3 = vec4(0.0);\n"
            "  vec4 R4 = vec4(0.0), R5 = vec4(0.0), R6 = vec4(0.0), R7 = vec4(0.0);\n"
            "  vec4 R8 = vec4(0.0), R9 = vec4(0.0), R10 = vec4(0.0), R11 = vec4(0.0);\n"
            "  vec4 oPos = vec4(0.0, 0.0, 0.0, 1.0), oD0 = vec4(0.0, 0.0, 0.0, 1.0);\n"
            "  vec4 oD1 = vec4(0.0, 0.0, 0.0, 1.0), oFog = vec4(0.0, 0.0, 0.0, 1.0);\n"
            "  vec4 oPts = vec4(0.0, 0.0, 0.0, 1.0), oB0 = vec4(0.0, 0.0, 0.0, 1.0);\n"
            "  vec4 oB1 = vec4(0.0, 0.0, 0.0, 1.0), oT0 = vec4(0.0, 0.0, 0.0, 1.0);\n"
            "  vec4 oT1 = vec4(0.0, 0.0, 0.0, 1.0), oT2 = vec4(0.0, 0.0, 0.0, 1.0);\n"
            "  vec4 oT3 = vec4(0.0, 0.0, 0.0, 1.0);\n"
            "  vec4 oUnused1, oUnused2, oUnused13, oUnused14, oUnused15;\n");
    *bp = b;
}

static void tail(Buf *b, const HleVshKey *k, bool fogw, bool zd, const char *mag);

static const char *const k_helpers[] = { "lit4", "log4", "exp4", "rsq4", "rcc4", "rcp4", "rcpz", "dst4", "cr",
                                         "max4", "min4", "sge4", "slt4", "ordz", "dphz", "dp4z", "dp3z", "dotz",
                                         "addz", "mulz", "zd", NULL };

size_t hle_vsh_glsl(const uint32_t *tokens, unsigned nslots, const HleVshKey *k,
                    char *buf, size_t cap)
{
    Buf b = { buf, cap, 0, false };
    head(&b, k);
    HleVshZ z;
    const bool rows = !k->wbuf && !k->zfree && hle_vsh_z(tokens, nslots, &z), zd = rows && k->zrev;
    for (unsigned i = 0; rows && i < z.ncap; i++) {
        put(&b, "  float zc%u = 0.0;\n", i);
    }
    for (unsigned i = 0; rows && i < z.narl; i++) {
        put(&b, "  int za%u = 0;\n", i);
    }
    bool final = false, fogw = false, cmp = false;
    for (unsigned s = 0; s < nslots && s < HLE_VSH_MAX_SLOTS && !cmp; s++) {
        Nv2aVshStep st;
        memset(&st, 0, sizeof(st));
        cmp = nv2a_vsh_parse_step(&st, tokens + 4 * s) == NV2AVPR_SUCCESS &&
              (st.mac.opcode == NV2AOP_SLT || st.mac.opcode == NV2AOP_SGE);
    }
    for (unsigned s = 0; s < nslots && s < HLE_VSH_MAX_SLOTS && !final; s++) {
        Nv2aVshStep st;
        memset(&st, 0, sizeof(st));
        if (nv2a_vsh_parse_step(&st, tokens + 4 * s) != NV2AVPR_SUCCESS) {
            return 0;
        }
        final = st.is_final;
        bool mac = st.mac.opcode != NV2AOP_NOP, ilu = st.ilu.opcode != NV2AOP_NOP;
        if (!mac && !ilu) {
            continue;
        }
        put(&b, "  { /* slot %u */\n", s);
        if (mac) {
            put(&b, "    vec4 m = ");
            op_expr(&b, &st.mac, cmp);
            put(&b, ";\n");
        }
        if (ilu) {
            put(&b, "    vec4 i = ");
            op_expr(&b, &st.ilu, cmp);
            put(&b, ";\n");
        }
        for (unsigned i = 0; rows && i < z.ncap; i++) {
            if (z.cap[i].slot == s) {
                put(&b, "    zc%u = %c.%c;\n", i, z.cap[i].ilu ? 'i' : 'm', k_sw[z.cap[i].comp]);
            }
        }
        for (unsigned o = 0; mac && o < 2; o++) {
            out_write(&b, &st.mac.outputs[o], "m", &fogw);
        }
        for (unsigned o = 0; ilu && o < 2; o++) {
            out_write(&b, &st.ilu.outputs[o], "i", &fogw);
        }
        for (unsigned i = 0; rows && i < z.narl; i++) {
            if (z.arl[i] == s) {
                put(&b, "    za%u = A0;\n", i);
            }
        }
        put(&b, "  }\n");
    }
    if (!final) {
        return 0;
    }
    if (zd) {
        put(&b, HLE_VSHZ_K_GLSL("%s", "%s"), z.scale, z.offset);
        put(&b, "  precise float zD = %s;\n", z.expr);
    }
    tail(&b, k, fogw, zd, rows && z.mag[0] ? z.mag : NULL);
    return b.overflow ? 0 : hle_glsl_prune(b.p, b.len, k_helpers);
}

size_t hle_vsh_glsl_wrap(const HleVshKey *k, const char *body, bool fogw, bool zd, char *buf, size_t cap)
{
    Buf b = { buf, cap, 0, false };
    head(&b, k);
    put(&b, "%s", body);
    tail(&b, k, fogw, zd, "zM");
    return b.overflow ? 0 : hle_glsl_prune(b.p, b.len, k_helpers);
}

/* main's end: the outputs from the registers, oPos (screen space) to clip
 * space. fogw: oFog was written. zd: zD is the depth from the far plane times
 * oPos.w (vsh_z.h), mag the size of the terms of W (NULL: not known). */
static void tail(Buf *bp, const HleVshKey *k, bool fogw, bool zd, const char *mag)
{
    Buf b = *bp;
    /* specular off (NV2A SPECULAR_ENABLE clear): the pixel stage sees
     * (0, 0, 0, 1) whatever the program wrote */
    const char *d1 = k->spec_off == 1 ? "vec4(0.0, 0.0, 0.0, 1.0)" :
                     k->spec_off ? "vec4(clamp(oD1.rgb, 0.0, 1.0), 1.0)" : "clamp(oD1, 0.0, 1.0)";
    const char *b1 = k->spec_off == 1 ? "vec4(0.0, 0.0, 0.0, 1.0)" :
                     k->spec_off ? "vec4(clamp(oB1.rgb, 0.0, 1.0), 1.0)" : "clamp(oB1, 0.0, 1.0)";
    put(&b, "  vDiffuse = clamp(oD0, 0.0, 1.0);\n"
            "  vSpecular = %s;\n"
            "  vBack0 = clamp(oB0, 0.0, 1.0);\n"
            "  vBack1 = %s;\n"
            "  vTex0 = oT0; vTex1 = oT1; vTex2 = oT2; vTex3 = oT3;\n", d1, b1);
    /* A program that leaves oFog alone keeps the last draw's last vertex's
     * (pb/pbdraw.c fog_need: Blade II), 0 till one wrote it. That is
     * unfogged under the table modes (factor 1 under FOGTABLEMODE NONE):
     * Halo draws its Bink movies with fog enabled through a program writing
     * no oFog, and they show on the console. */
    if (fogw) {
        /* an infinite or NaN distance: one past any other, psh.c's factor
         * for it (by its bits: isnan is the compiler's to drop) */
        put(&b, "  vFog = (floatBitsToUint(oFog.x) & 0x7F800000u) == 0x7F800000u ? 1.0e36 : clamp(oFog.x, -1.0e20, 1.0e20);\n");
    } else {
        put(&b, "  vFog = %s;\n", k->fog_table ? "carry.x" : "1.0");
    }
    put(&b, /* the console draws no point wider than 64 pixels */
            "  gl_PointSize = clamp(carry.y > 0.0 ? carry.y : oPts.x, 1.0, 64.0) * float(max((pc.flags >> 16) & 255u, 1u));\n"
            /* screen space -> clip space (the NV2A rasterizer's subpixel
             * placement, ff.h) */
            "  float w = oPos.w;\n"
            "  if (w == 0.0) w = 1.0;\n"
            /* the NV2A keeps w finite (magnitude at most 2^64): D3D's XYZRHW
             * pass-through takes RCP of rhw, and rhw 0 (Otogi's title art)
             * would make w +inf and drop the primitive */
            "  if (isinf(w)) w = w > 0.0 ? uintBitsToFloat(0x5F800000u) : uintBitsToFloat(0xDF800000u);\n"
            "  vec2 scr = oPos.xy;\n"
            HLE_SUBPIXEL_GLSL("scr")
            HLE_TEXEL_EDGE_SOLID_GLSL("scr", "proj.w > 0.0 && w != 1.0")
            "  vec2 ndc = scr * pc.vp + vec2(-1.0, 1.0);\n");
    /* The NV2A clips on the depth it tests: under W-buffering that is w (the
     * pixel stage's), and without a depth test nothing. The program's z then
     * must not clip the primitive (Forza's sky dome past the far plane, its
     * minimap at z far below 0), so the clip z only keeps w >= 0. */
    if (!k->wbuf && !k->zfree) {
        if (k->zrev) {
            /* the buffer holds the distance to the far plane (draw.c zrev) */
            put(&b, HLE_ZNORM_GLSL("(16777215.0 - oPos.z)", "zN"));
            /* in front of the near plane by less than a step: clipped all the
             * same, though the subtraction rounds it onto the plane */
            put(&b, "  if (oPos.z < 0.0) zN = max(zN, uintBitsToFloat(0x3F800001u));\n");
        } else {
            put(&b, HLE_ZNORM_GLSL("oPos.z", "zN"));
        }
    }
    put(&b, "  gl_Position = vec4(ndc * w, %s, w);\n", k->wbuf || k->zfree ? "0.0" : "zN * w");
    if (zd) {
        /* oPos.w as the program left it: else its 1 / w was another. A
         * vertex on the near or the far plane stays on it: rounded a few
         * steps past, it would be clipped */
        put(&b, "  if (w == oPos.w && abs(zD) < 1.0e30) {\n"
                "    float ze = 4.0 / 16777216.0 * w;\n"
                "    gl_Position.z = zD < 0.0 && zD > -ze ? 0.0 : zD > w && zD < w + ze ? w : zD;\n"
                "  }\n");
    }
    if (!k->wbuf && !k->zfree) {
        /* the scene's projection instead of the mesh's own rounding of it
         * (zproj.h), where that is all they differ by; the primitive is
         * clipped where the program would have it. A buffer that isn't of
         * distances to the far plane (a GPU without D24) gets W less that */
        put(&b, "  if (proj.z >= 0.0 && w == oPos.w) {\n"
                "    precise float zO = gl_Position.z, zc = %s;\n"
                "    if (abs(zO - zc) <= proj.z + (%s) * 4.8e-7 && (zc < 0.0) == (zO < 0.0) && (zc > w) == (zO > w)) {\n"
                "      gl_Position.z = zc;\n"
                "    }\n"
                "  }\n", k->zrev ? "w * proj.x + proj.y" : "w - (w * proj.x + proj.y)", mag ? mag : "abs(w) * 0.4");
    }
    if (k->zclamp && g_hle_glsl_zclamp) {
        put(&b, HLE_ZCLAMP_GLSL);
    }
    if (g_hle_glsl_zw) {
        put(&b, HLE_ZW_NUDGE_GLSL);
    }
    put(&b, "%s}\n", k->wbuf ? "  vW = w;\n" : "");
    *bp = b;
}
