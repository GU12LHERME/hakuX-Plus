/*
 * hakuX HLE GPU (hakuX Plus) — a vertex program's depth, from the far plane.
 *
 * A program leaves oPos.z = Z / W, scaled to the depth buffer's range, with
 * Z and W two dot products of the position with the matrix's rows. Far away
 * the two are nearly the same number, so the depth sits next to 1.0 and
 * keeps only the last bits of either's rounding: a step or three of a 24-bit
 * buffer, different at every vertex. Two walls a few steps apart (a
 * building's windows in front of its bricks) then show through each other,
 * and flicker as the camera moves.
 *
 * Here the program's operations are followed back from oPos.z and oPos.w, and
 * W - Z is written with the subtraction moved into the constants: the row
 * W's coefficients less Z's. What is left of the position's rounding is of
 * the size of the distance to the far plane, not of 1.0, and the constants'
 * own rounding is the same for every vertex of a matrix, which moves two
 * walls together. The buffer holds that distance (vk/draw.c, zrev).
 */
#ifndef HW_XBOX_HLE_SHADER_VSH_Z_H
#define HW_XBOX_HLE_SHADER_VSH_Z_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define HLE_VSHZ_CAPS 24
#define HLE_VSHZ_ROWS 5

/* A number the program takes from its constants: sign 0 is 0.0, reg 255 is
 * 1.0, else c[reg]'s component comp */
typedef struct HleVshZRef { int8_t sign; uint8_t reg, comp; } HleVshZRef;

/* The two rows as constants, a term each: the depth's and the distance's
 * factor of the same number of the position, one: the number that is 1.0 (the
 * rows' translation). n 0: not that simple, or constants A0 picks. Z / W is
 * then scaled by the product of scale and moved by offset. */
typedef struct HleVshZRows {
    uint8_t n;
    bool some;                          /* n 0, but the depth is Z / W (constants A0 picks) */
    struct { HleVshZRef z, w; bool one; } row[HLE_VSHZ_ROWS];
    HleVshZRef scale[2], offset;
} HleVshZRows;

typedef struct HleVshZ {
    /* Results of the program the expression reads: float zc<i> takes
     * component comp of slot's MAC (ilu 0) or ILU (1) result, before its
     * registers are written; int za<i> takes A0 after slot (arl) */
    struct { uint8_t slot, ilu, comp; } cap[HLE_VSHZ_CAPS];
    uint8_t arl[HLE_VSHZ_CAPS];
    unsigned ncap, narl;
    char scale[96], offset[32];     /* GLSL: what the program multiplies Z by, and adds after 1 / W */
    char expr[6144];                /* GLSL: W less Z in the buffer's range, times the
                                       constants of zk (HLE_VSHZ_K_GLSL) */
    char mag[768];                  /* GLSL: the size of W's terms ("": not told apart) */
    HleVshZRows rows;
} HleVshZ;

/* zk for Z's scale and offset as the program has them: W's factor, then Z's,
 * the scale over 2^24 - 1 (2^-24 + 2^-48), as a float (1.0 for D3D's scale)
 * and what it leaves out */
#define HLE_VSHZ_K_GLSL(scale, offset) \
    "  precise vec2 zs = vec2(" scale ") * vec2(uintBitsToFloat(0x33800000u), uintBitsToFloat(0x27800000u));\n" \
    "  precise vec2 zo = vec2(" offset ") * vec2(uintBitsToFloat(0x33800000u), uintBitsToFloat(0x27800000u));\n" \
    "  precise float zh = zs.x + zs.y;\n" \
    "  precise vec3 zk = vec3((1.0 - zo.x) - zo.y, zh, zs.y - (zh - zs.x));\n"
/* zk.x * w - (zk.y + zk.z) * z: what the two rows' coefficients differ by */
#define HLE_VSHZ_LIB_GLSL \
    "float zd(vec3 k, float w, float z) { precise float r = (k.x * w - k.y * z) - k.z * z; return r; }\n"

/* False: the program computes its depth some other way (or it has none). */
bool hle_vsh_z(const uint32_t *tokens, unsigned nslots, HleVshZ *z);

#endif
