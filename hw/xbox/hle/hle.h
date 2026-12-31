/*
 * hakuX HLE GPU — runtime state and the host-facing API.
 */
#ifndef HW_XBOX_HLE_HLE_H
#define HW_XBOX_HLE_HLE_H

#include "hw/xbox/hle/core/xbe.h"

typedef enum HlePosture {
    HLE_POSTURE_OFF = 0,
    HLE_POSTURE_REPLACE = 2,
} HlePosture;

#define HLE_MAX_LIB_RANGES 8

typedef struct HleTitle {
    uint64_t fp;
    HleXbeInfo xbe;
    /* the D3D library's sections (diagnostics) */
    uint32_t lib_lo[HLE_MAX_LIB_RANGES], lib_hi[HLE_MAX_LIB_RANGES];
    unsigned nlib;
} HleTitle;

typedef struct HleRuntime {
    HlePosture posture;
    HleTitle title;
} HleRuntime;

extern HleRuntime g_hle;

/* Why the HLE GPU could not start (the Vulkan driver's shortfall), for the
 * user; empty while it can. */
extern char g_hle_unavailable[256];

void hle_init(void);
const char *hle_posture_name(HlePosture p);
void hle_log(const char *tag, const char *fmt, ...) G_GNUC_PRINTF(2, 3);

/* The HLE GPU renders the titles (HAKUX_HLE_MODE=replace). */
static inline bool hle_active(void)
{
    return g_hle.posture != HLE_POSTURE_OFF;
}

/* hakuX Plus: anisotropic filtering of the mipmapped textures, at least this
 * much (the app's "aniso=2".."aniso=16"; 0: the game's own; vk/draw.c). */
extern uint32_t g_hle_aniso;

/* Title lifecycle (core/title.c): the XBE mapped now, in push-buffer mode
 * (vCPU thread, before its code runs). */
void hle_title_start(void);
void hle_title_stop(void);
bool hle_title_in_lib(uint32_t va);

/* hakuX Plus: the passes, clears and draws of the next frames in a file (the menu's report of a defect; any thread) */
void hle_draw_report(const char *path, unsigned frames);

#endif
