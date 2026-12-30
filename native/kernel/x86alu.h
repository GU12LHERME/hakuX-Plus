/*
 * hakuX native core — the x86's integer arithmetic and its flags, for the
 * instructions the kernel does itself (x86mmio.c). Pure: tests/hle/test_x86alu.c
 * holds it against a real x86 where the tests run on one.
 */
#ifndef NATIVE_KERNEL_X86ALU_H
#define NATIVE_KERNEL_X86ALU_H

#include <stdbool.h>
#include <stdint.h>

/* The first eight are the encoding's (opcode bits 5:3, or ModRM's reg). */
enum {
    NC_ALU_ADD, NC_ALU_OR, NC_ALU_ADC, NC_ALU_SBB, NC_ALU_AND, NC_ALU_SUB, NC_ALU_XOR, NC_ALU_CMP,
    NC_ALU_TEST, NC_ALU_INC, NC_ALU_DEC,
};

#define NC_FL_CF 0x001u
#define NC_FL_PF 0x004u
#define NC_FL_AF 0x010u
#define NC_FL_ZF 0x040u
#define NC_FL_SF 0x080u
#define NC_FL_OF 0x800u
#define NC_FL_ALL 0x8D5u

/* a op b of bytes-wide values (1, 2, 4): the result, and the flags as the
 * x86 leaves them (AF clear after a logical operation, where it is
 * undefined). INC and DEC take b as 1 and keep CF. */
static inline uint32_t nc_x86_alu(int op, uint32_t a, uint32_t b, unsigned bytes, uint32_t *eflags)
{
    const uint32_t mask = bytes == 4 ? 0xFFFFFFFFu : (1u << (8 * bytes)) - 1;
    const uint32_t sign = 1u << (8 * bytes - 1);
    const uint32_t cin = (op == NC_ALU_ADC || op == NC_ALU_SBB) ? *eflags & NC_FL_CF : 0;
    uint32_t fl = 0, r;
    a &= mask;
    b = (op == NC_ALU_INC || op == NC_ALU_DEC) ? 1 : b & mask;
    switch (op) {
    case NC_ALU_ADD:
    case NC_ALU_ADC:
    case NC_ALU_INC: {
        const uint64_t s = (uint64_t)a + b + cin;
        r = (uint32_t)s & mask;
        fl |= s > mask ? NC_FL_CF : 0;
        fl |= (~(a ^ b) & (a ^ r) & sign) ? NC_FL_OF : 0;
        fl |= ((a ^ b ^ r) & 0x10) ? NC_FL_AF : 0;
        break;
    }
    case NC_ALU_SUB:
    case NC_ALU_SBB:
    case NC_ALU_CMP:
    case NC_ALU_DEC:
        r = (a - b - cin) & mask;
        fl |= (uint64_t)a < (uint64_t)b + cin ? NC_FL_CF : 0;
        fl |= ((a ^ b) & (a ^ r) & sign) ? NC_FL_OF : 0;
        fl |= ((a ^ b ^ r) & 0x10) ? NC_FL_AF : 0;
        break;
    case NC_ALU_OR:
        r = a | b;
        break;
    case NC_ALU_XOR:
        r = a ^ b;
        break;
    default:            /* AND, TEST */
        r = a & b;
        break;
    }
    fl |= __builtin_parity(r & 0xFF) ? 0 : NC_FL_PF;
    fl |= r ? 0 : NC_FL_ZF;
    fl |= (r & sign) ? NC_FL_SF : 0;
    if (op == NC_ALU_INC || op == NC_ALU_DEC) {
        fl = (fl & ~NC_FL_CF) | (*eflags & NC_FL_CF);
    }
    *eflags = (*eflags & ~NC_FL_ALL) | fl;
    return r;
}

/* Whether the operation writes its result (CMP and TEST only set the flags). */
static inline bool nc_x86_alu_writes(int op)
{
    return op != NC_ALU_CMP && op != NC_ALU_TEST;
}

#endif
