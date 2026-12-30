/*
 * hakuX Plus: the GP's and EP's programs compiled to the host's code
 * (dsp56300, xemu's: github.com/mborgerson/dsp56300), beside the
 * interpreter (dsp_cpu.c). The two share the memories, which stay in the
 * interpreter's core: only the registers, the stack and the interrupts'
 * state are the engine's own, copied when the engine changes and around
 * savestates.
 */
#ifndef HAKUX_APU_DSP_JIT_H
#define HAKUX_APU_DSP_JIT_H

#include <stdbool.h>
#include <stdint.h>

#include "dsp.h"

/* The DSP's engine from now on (false: the interpreter, or this build has
 * no JIT: the interpreter stays). Between frames only. */
bool dsp_set_jit(DSPState *dsp, bool on);
bool dsp_jit_built(void);

/* dsp.c's: the engine's half of each call, for a DSP with one */
void dsp_jit_reset(DSPState *dsp);
void dsp_jit_run(DSPState *dsp, int cycles);
void dsp_jit_forget(DSPState *dsp);                             /* P memory written whole */
void dsp_jit_pram(DSPState *dsp, uint32_t address, uint32_t value);
bool dsp_jit_idle(DSPState *dsp);
void dsp_jit_set_idle(DSPState *dsp, bool idle);
uint32_t dsp_jit_cycles(DSPState *dsp);
void dsp_jit_set_cycles(DSPState *dsp, uint32_t n);
void dsp_jit_to_core(DSPState *dsp);                            /* its state into the core's fields */
void dsp_jit_from_core(DSPState *dsp);
/* blocks compiled and the time that took (ns), so far */
void dsp_jit_stats(DSPState *dsp, uint64_t *blocks, uint64_t *ns);
void dsp_jit_destroy(DSPState *dsp);

#endif
