/*
 * hakuX Plus: the DSPs' JIT engine (dsp_jit.h).
 *
 * After xemu's hw/xbox/mcpx/apu/dsp/dsp_jit.c,
 * Copyright (c) 2026 Matt Borgerson
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */
#include "native/dev/apu/apu_base.h"
#include "dsp_state.h"
#include "dsp_jit.h"

#ifdef HAKUX_DSP_JIT
#include <dsp56300.h>

/* The interpreter's interrupts in the architecture's vector table (vector
 * address / 2, DSP56300FM table 2-2) */
static const int k_slot[4] = {
    0,  /* RESET, vector 0x00 */
    2,  /* ILLEGAL, 0x04 */
    1,  /* STACK_ERROR, 0x02 */
    4,  /* TRAP, 0x08 */
};

static Dsp56300Jit *jit_of(DSPState *dsp)
{
    return (Dsp56300Jit *)dsp->jit;
}

static uint32_t periph_read(void *opaque, uint32_t address)
{
    DSPState *dsp = opaque;
    return dsp->core.read_peripheral(&dsp->core, address);
}

static void periph_write(void *opaque, uint32_t address, uint32_t value)
{
    DSPState *dsp = opaque;
    dsp->core.write_peripheral(&dsp->core, address, value & 0xFFFFFF);
}

bool dsp_jit_built(void)
{
    return true;
}

static void create(DSPState *dsp)
{
    dsp_core_t *c = &dsp->core;
    /* X: its RAM, the mix buffer at both its addresses, the peripherals */
    const Dsp56300MemoryRegion x[] = {
        { .start = 0, .end = 0xC00, .kind = DSP56300_REGION_BUFFER, .data.buffer = { c->xram, 0 } },
        { .start = 0xC00, .end = 0x1000, .kind = DSP56300_REGION_BUFFER, .data.buffer = { c->mixbuffer, 0 } },
        { .start = DSP_MIXBUFFER_BASE, .end = DSP_MIXBUFFER_BASE + DSP_MIXBUFFER_SIZE,
          .kind = DSP56300_REGION_BUFFER, .data.buffer = { c->mixbuffer, 0 } },
        { .start = DSP_PERIPH_BASE, .end = 0x1000000, .kind = DSP56300_REGION_CALLBACK,
          .data.callback = { dsp, periph_read, periph_write } },
    };
    const Dsp56300MemoryRegion y[] = {
        { .start = 0, .end = DSP_YRAM_SIZE, .kind = DSP56300_REGION_BUFFER, .data.buffer = { c->yram, 0 } },
    };
    const Dsp56300MemoryRegion p[] = {
        { .start = 0, .end = DSP_PRAM_SIZE, .kind = DSP56300_REGION_BUFFER, .data.buffer = { c->pram, 0 } },
    };
    const Dsp56300CreateInfo info = {
        .memory_map = { x, ARRAY_SIZE(x), y, ARRAY_SIZE(y), p, ARRAY_SIZE(p) },
    };
    dsp->jit = dsp56300_create(&info);
}

bool dsp_set_jit(DSPState *dsp, bool on)
{
    if (on == (dsp->jit != NULL)) {
        return on;
    }
    if (on) {
        create(dsp);
        if (dsp->jit) {
            dsp_jit_from_core(dsp);
        }
    } else {
        dsp_jit_to_core(dsp);
        dsp_jit_destroy(dsp);
        memset(dsp->core.pram_opcache, 0, sizeof(dsp->core.pram_opcache));
    }
    return dsp->jit != NULL;
}

void dsp_jit_destroy(DSPState *dsp)
{
    if (dsp->jit) {
        dsp56300_destroy(jit_of(dsp));
        dsp->jit = NULL;
    }
}

void dsp_jit_reset(DSPState *dsp)
{
    dsp56300_reset(jit_of(dsp));
}

void dsp_jit_run(DSPState *dsp, int cycles)
{
    dsp56300_run(jit_of(dsp), cycles);
}

void dsp_jit_forget(DSPState *dsp)
{
    dsp56300_invalidate_cache(jit_of(dsp));
}

void dsp_jit_pram(DSPState *dsp, uint32_t address, uint32_t value)
{
    dsp56300_write_memory(jit_of(dsp), DSP56300_MEM_SPACE_P, address, value);
}

bool dsp_jit_idle(DSPState *dsp)
{
    return dsp56300_halt_requested(jit_of(dsp));
}

void dsp_jit_set_idle(DSPState *dsp, bool idle)
{
    dsp56300_set_halt_requested(jit_of(dsp), idle);
}

uint32_t dsp_jit_cycles(DSPState *dsp)
{
    return dsp56300_cycle_count(jit_of(dsp));
}

void dsp_jit_set_cycles(DSPState *dsp, uint32_t n)
{
    dsp56300_set_cycle_count(jit_of(dsp), n);
}

void dsp_jit_stats(DSPState *dsp, uint64_t *blocks, uint64_t *ns)
{
    Dsp56300JitStats s;
    memset(&s, 0, sizeof(s));
    if (dsp->jit) {
        dsp56300_get_jit_stats(jit_of(dsp), &s);
    }
    *blocks = s.compiles;
    *ns = s.compile_ns;
}

void dsp_jit_to_core(DSPState *dsp)
{
    dsp_core_t *c = &dsp->core;
    Dsp56300State s;
    dsp56300_get_state(jit_of(dsp), &s);
    c->pc = s.pc;
    c->cur_inst_len = s.pc_advance;
    c->loop_rep = s.loop_rep;
    c->pc_on_rep = s.pc_on_rep;
    c->cycle_count = s.cycle_count;
    c->is_idle = s.halt_requested;
    c->interrupt_state = s.interrupts.state;
    c->interrupt_instr_fetch = (uint16_t)s.interrupts.vector_addr;
    c->interrupt_save_pc = (uint16_t)s.interrupts.saved_pc;
    c->interrupt_ipl_to_raise = s.interrupts.ipl_to_raise;
    c->interrupt_pipeline_count = s.interrupts.pipeline_stage;
    c->interrupt_counter = 0;
    for (unsigned i = 0; i < 4; i++) {
        const unsigned k = (unsigned)k_slot[i];
        c->interrupt_ipl[i] = s.interrupts.ipl[k];
        c->interrupt_is_pending[i] = (s.interrupts.pending_bits[k / 64] >> (k % 64)) & 1;
        c->interrupt_counter += c->interrupt_is_pending[i];
    }
    dsp->save_cycles = s.cycle_budget;
    _Static_assert(DSP_REG_MAX == DSP56300_REG_COUNT, "the same register file");
    memcpy(c->registers, s.registers, sizeof(c->registers));
    memcpy(c->stack, s.stack, sizeof(c->stack));
}

void dsp_jit_from_core(DSPState *dsp)
{
    const dsp_core_t *c = &dsp->core;
    Dsp56300State s;
    memset(&s, 0, sizeof(s));
    s.pc = c->pc;
    s.pc_advance = c->cur_inst_len;
    s.pc_on_rep = c->pc_on_rep != 0;
    s.cycle_count = c->cycle_count;
    s.cycle_budget = dsp->save_cycles;
    s.loop_rep = c->loop_rep != 0;
    s.halt_requested = c->is_idle;
    s.interrupts.state = (uint8_t)c->interrupt_state;
    s.interrupts.vector_addr = c->interrupt_instr_fetch;
    s.interrupts.saved_pc = c->interrupt_save_pc;
    s.interrupts.ipl_to_raise = (uint8_t)c->interrupt_ipl_to_raise;
    s.interrupts.pipeline_stage = (uint8_t)c->interrupt_pipeline_count;
    for (unsigned i = 0; i < 4; i++) {
        const unsigned k = (unsigned)k_slot[i];
        s.interrupts.ipl[k] = (int8_t)c->interrupt_ipl[i];
        s.interrupts.pending_bits[k / 64] |= (uint64_t)(c->interrupt_is_pending[i] != 0) << (k % 64);
    }
    memcpy(s.registers, c->registers, sizeof(c->registers));
    memcpy(s.stack, c->stack, sizeof(c->stack));
    /* the interpreter's address registers are 16 bits: linear addressing's
     * modifier all ones, the offsets signed */
    for (unsigned i = 0; i < 8; i++) {
        if (s.registers[DSP_REG_M0 + i] == 0xFFFF) {
            s.registers[DSP_REG_M0 + i] = 0xFFFFFF;
        }
        if (s.registers[DSP_REG_N0 + i] & 0x8000) {
            s.registers[DSP_REG_N0 + i] |= 0xFF0000;
        }
    }
    dsp56300_set_state(jit_of(dsp), &s);
    dsp56300_invalidate_cache(jit_of(dsp));
}

#else

bool dsp_jit_built(void) { return false; }
bool dsp_set_jit(DSPState *dsp, bool on) { return false; }
void dsp_jit_destroy(DSPState *dsp) { }
void dsp_jit_reset(DSPState *dsp) { }
void dsp_jit_run(DSPState *dsp, int cycles) { }
void dsp_jit_forget(DSPState *dsp) { }
void dsp_jit_pram(DSPState *dsp, uint32_t address, uint32_t value) { }
bool dsp_jit_idle(DSPState *dsp) { return true; }
void dsp_jit_set_idle(DSPState *dsp, bool idle) { }
uint32_t dsp_jit_cycles(DSPState *dsp) { return 0; }
void dsp_jit_set_cycles(DSPState *dsp, uint32_t n) { }
void dsp_jit_to_core(DSPState *dsp) { }
void dsp_jit_from_core(DSPState *dsp) { }
void dsp_jit_stats(DSPState *dsp, uint64_t *blocks, uint64_t *ns) { *blocks = *ns = 0; }

#endif
