/*
 * hakuX HLE GPU (hakuX Plus) — one projection for all of a scene's meshes.
 *
 * A game multiplies each mesh's place by the camera's matrix, and the product
 * is rounded: in a city two thousand metres wide the last column is off by
 * about a tenth of a millimetre, the depth's row and the distance's row (W)
 * each their own way. With a near plane at 0.1 that is a depth some 30 steps
 * of a 24-bit buffer off at 50 m (100 and more at worst), the same for the
 * whole mesh, and another with every move of the camera: a billboard's sheet
 * and its frame, two meshes on the same plane, take turns in front (Ultimate
 * Spider-Man).
 *
 * Under a perspective projection the depth is a function of W alone:
 * Z = A W - B, A and B the near and far planes' for every mesh. Here A and B
 * are read back from a draw's rows; one that differs from a projection
 * already seen by no more than its own rounding is that projection, and the
 * vertex shader then takes the depth from W (vsh.c tail): what is left of
 * the rounding is W's, a fraction of a step. Rows that aren't a
 * perspective's, and projections that differ by more, are left alone.
 */
#ifndef HW_XBOX_HLE_SHADER_ZPROJ_H
#define HW_XBOX_HLE_SHADER_ZPROJ_H

#include <stdbool.h>
#include <stdint.h>

#include "hw/xbox/hle/shader/vsh_z.h"

#define HLE_ZPROJ_MAX 16

/* (1 - depth) * W = x W + y, of the range 0..1 */
typedef struct HleZProjEnt {
    double x, y;
    double tol, tol_now;                /* the rounding of y met: in the frames before (fading), in this one */
    double sx, sy;                      /* this frame's draws' differences from x and y, summed */
    uint32_t n;                         /* and how many they were */
    uint32_t tuned;                     /* the frames x and y took their mean from */
    uint64_t used, total;               /* the last frame that drew with it; its draws */
} HleZProjEnt;

typedef struct HleZProj {
    HleZProjEnt e[HLE_ZPROJ_MAX];
    unsigned n;
    int cur;                            /* the last draw's; -1 none */
    uint64_t frame;
} HleZProj;

void hle_zproj_init(HleZProj *p);
/* A draw's projection for the vertex shader (proj): x, y, how far the
 * program's own depth may be from it (negative: none), 0. r NULL or n 0: the rows
 * aren't known, the last draw's projection stands for it. depth_max: the
 * buffer's largest value. */
void hle_zproj_draw(HleZProj *p, const HleVshZRows *r, const float (*c)[4], double depth_max, float out[4]);
/* Whether W changes with the position: a scene in perspective, not a flat
 * picture (rows not known, of a Z / W: taken for one, their w tells the
 * shader) */
bool hle_zproj_solid(const HleVshZRows *r, const float (*c)[4]);
/* A frame ended */
void hle_zproj_frame(HleZProj *p);

#endif
