#include "native/kernel/x86alu.h"
#include "hle_test.h"

static uint32_t run(int op, uint32_t a, uint32_t b, unsigned bytes, uint32_t fl)
{
    uint32_t f = fl;
    nc_x86_alu(op, a, b, bytes, &f);
    return f;
}

static void test_known(void)
{
    uint32_t f = 0;
    HT_EQ_U32(nc_x86_alu(NC_ALU_ADD, 0xFFFFFFFFu, 1, 4, &f), 0);
    HT_EQ_U32(f, NC_FL_CF | NC_FL_ZF | NC_FL_PF | NC_FL_AF);
    HT_EQ_U32(run(NC_ALU_CMP, 0x80000000u, 1, 4, 0), NC_FL_OF | NC_FL_PF | NC_FL_AF);
    HT_EQ_U32(run(NC_ALU_CMP, 1, 2, 1, 0), NC_FL_CF | NC_FL_SF | NC_FL_PF | NC_FL_AF);
    HT_EQ_U32(run(NC_ALU_TEST, 0x10, 0x01, 4, NC_FL_CF | NC_FL_OF | 0x202), NC_FL_ZF | NC_FL_PF | 0x202);
    f = NC_FL_CF;
    HT_EQ_U32(nc_x86_alu(NC_ALU_INC, 0x7FFF, 0, 2, &f), 0x8000);
    HT_EQ_U32(f, NC_FL_CF | NC_FL_OF | NC_FL_SF | NC_FL_PF | NC_FL_AF);
}

#if defined(__x86_64__)
/* The real thing: memory op register, in each width, flags in and out. */
#define REAL(name, insn, type, con) \
static uint32_t name(uint32_t *mem, uint32_t src, uint32_t fl) \
{ \
    uint64_t f = fl | 2; \
    type m = (type)*mem; \
    /* past the red zone, and the memory through a register: the stack moves */ \
    __asm__ volatile("leaq -128(%%rsp), %%rsp\n\tpushq %0\n\tpopfq\n\t" insn \
                     "\n\tpushfq\n\tpopq %0\n\tleaq 128(%%rsp), %%rsp" \
                     : "+&r"(f) : "r"(&m), con((type)src) : "cc", "memory"); \
    *mem = m; \
    return (uint32_t)f & NC_FL_ALL; \
}
#define REALS(op) \
    REAL(op##_4, #op "l %2, (%1)", uint32_t, "r") \
    REAL(op##_2, #op "w %2, (%1)", uint16_t, "r") \
    REAL(op##_1, #op "b %2, (%1)", uint8_t, "q")
REALS(add) REALS(or) REALS(adc) REALS(sbb) REALS(and) REALS(sub) REALS(xor) REALS(cmp) REALS(test)
#undef REALS
#define REALS(op) \
    REAL(op##_4, #op "l (%1)", uint32_t, "r") \
    REAL(op##_2, #op "w (%1)", uint16_t, "r") \
    REAL(op##_1, #op "b (%1)", uint8_t, "q")
REALS(inc) REALS(dec)

typedef uint32_t (*Real)(uint32_t *, uint32_t, uint32_t);
static const Real k_real[11][3] = {
    {add_1, add_2, add_4}, {or_1, or_2, or_4}, {adc_1, adc_2, adc_4}, {sbb_1, sbb_2, sbb_4},
    {and_1, and_2, and_4}, {sub_1, sub_2, sub_4}, {xor_1, xor_2, xor_4}, {cmp_1, cmp_2, cmp_4},
    {test_1, test_2, test_4}, {inc_1, inc_2, inc_4}, {dec_1, dec_2, dec_4},
};

static uint32_t g_x = 0x12345678;
static uint32_t rnd(void)
{
    static const uint32_t edge[] = {0, 1, 2, 0xF, 0x10, 0x7F, 0x80, 0xFF, 0x100, 0x7FFF, 0x8000, 0xFFFF,
                                    0x10000, 0x7FFFFFFF, 0x80000000, 0xFFFFFFFE, 0xFFFFFFFF};
    g_x ^= g_x << 13;
    g_x ^= g_x >> 17;
    g_x ^= g_x << 5;
    return g_x & 0x300 ? g_x : edge[(g_x >> 12) % 17];
}

static void test_against_this_cpu(void)
{
    for (int i = 0; i < 3000000; i++) {
        const int op = i % 11, w = (i / 11) % 3;
        const unsigned bytes = 1u << w;
        const uint32_t mask = bytes == 4 ? 0xFFFFFFFFu : (1u << (8 * bytes)) - 1;
        const uint32_t a = rnd() & mask, b = rnd(), in = rnd() & NC_FL_ALL;
        uint32_t mem = a, f = in | 0x202;
        uint32_t want = k_real[op][w](&mem, b, in);
        const uint32_t r = nc_x86_alu(op, a, b, bytes, &f);
        uint32_t skip = 0;      /* AF is undefined after the logical ones */
        if (op == NC_ALU_OR || op == NC_ALU_AND || op == NC_ALU_XOR || op == NC_ALU_TEST) {
            skip = NC_FL_AF;
        }
        if ((nc_x86_alu_writes(op) && r != (mem & mask)) || ((f ^ want) & NC_FL_ALL & ~skip) || (f & ~NC_FL_ALL) != 0x202) {
            fprintf(stderr, "op %d %u bytes %08x %08x flags %03x: %08x %03x, this CPU %08x %03x\n", op, bytes, a, b, in, r,
                    f, mem, want);
            HT_CHECK(false);
            return;
        }
    }
}
#endif

int main(void)
{
    HT_RUN(test_known);
#if defined(__x86_64__)
    HT_RUN(test_against_this_cpu);
#endif
    HT_DONE();
}
