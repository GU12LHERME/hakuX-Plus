/*
 * hakuX HLE GPU — the emulation's work told to Android (ADPF, API 33).
 *
 * The three threads a frame goes through (the vCPU, the decoder, the render
 * thread) work in bursts and wait on each other and on the vblank; a CPU
 * governor that goes by load lets the clocks down in the waits, and the next
 * burst runs late. A performance hint session names the threads and, each
 * frame, how much of it the busiest one worked: over the target the system
 * raises their clocks, well under it (a game the GPU holds back) it lets
 * them fall, and the GPU has the heat they save.
 */
#ifndef HW_XBOX_HLE_UTIL_HINT_H
#define HW_XBOX_HLE_UTIL_HINT_H

#include <stdbool.h>
#include <stdint.h>

/* The part of a frame a thread may work before more clock is asked for, and
 * the frame the reports are scaled to (the titles' cadences differ, and
 * change): one vblank. */
#define HLE_HINT_FRAME_NS   16683333ll
#define HLE_HINT_TARGET_NS  (HLE_HINT_FRAME_NS * 6 / 10)

/* The calling thread is one of the frame's. */
void hle_hint_thread(void);
/* A frame of the title's ended (the decode thread, at its swap). */
void hle_hint_frame(void);

/* Pure: the busiest thread's work in a frame of wall ns, scaled to
 * HLE_HINT_FRAME_NS; 0 when there is nothing to report. */
static inline int64_t hle_hint_scaled(int64_t work, int64_t wall)
{
    if (work <= 0 || wall <= 0) {
        return 0;
    }
    if (work > wall) {
        work = wall;
    }
    const int64_t v = (int64_t)((double)work / (double)wall * (double)HLE_HINT_FRAME_NS);
    return v > 0 ? v : 1;
}

#endif
