/*
 * What a game asks of the emulator, timed: an Xbox program (nxdk) for the
 * core test. Each line goes to the kernel's debug log: "bench <name> <ms>".
 */
#include <hal/debug.h>
#include <hal/video.h>
#include <windows.h>
#include <xboxkrnl/xboxkrnl.h>
#include <xmmintrin.h>
#include <string.h>

static volatile unsigned sink;
static volatile float fsink;
static double now_ms(void)
{
    LARGE_INTEGER t, f;
    QueryPerformanceCounter(&t);
    QueryPerformanceFrequency(&f);
    return (double)t.QuadPart * 1000.0 / (double)f.QuadPart;
}

static void b_int(void)
{
    unsigned x = 12345, n = 0;
    for (unsigned i = 0; i < 60000000; i++) {
        x = x * 1664525u + 1013904223u;
        if (x & 0x10000) n += x >> 24; else n ^= x;
    }
    sink = n;
}

typedef unsigned (*Fn)(unsigned);
static __attribute__((noinline)) unsigned f0(unsigned a) { return a + 1; }
static __attribute__((noinline)) unsigned f1(unsigned a) { return a ^ 0x55; }
static __attribute__((noinline)) unsigned f2(unsigned a) { return a * 3; }
static __attribute__((noinline)) unsigned f3(unsigned a) { return a >> 1; }
static Fn volatile table[4] = {f0, f1, f2, f3};
static void b_calls(void)
{
    unsigned x = 1;
    for (unsigned i = 0; i < 20000000; i++) x = table[(x ^ i) & 3](x);
    sink = x;
}

static void b_x87(void)
{
    double a = 1.0, b = 0.5;
    for (unsigned i = 0; i < 12000000; i++) {
        a = a * 0.999 + b * 0.25;
        b = b * 0.75 + a / 3.0;
        if (a > 100.0) a -= 100.0;
    }
    fsink = (float)(a + b);
}

static void b_sse(void)
{
    static __m128 m[4], v[256];
    for (int i = 0; i < 4; i++) m[i] = _mm_set_ps(0.1f * i, 0.2f, 0.3f, 0.4f);
    for (int i = 0; i < 256; i++) v[i] = _mm_set1_ps(1.0f + i);
    for (unsigned k = 0; k < 40000; k++) {
        for (int i = 0; i < 256; i++) {
            __m128 p = v[i];
            __m128 r = _mm_mul_ps(_mm_shuffle_ps(p, p, 0x00), m[0]);
            r = _mm_add_ps(r, _mm_mul_ps(_mm_shuffle_ps(p, p, 0x55), m[1]));
            r = _mm_add_ps(r, _mm_mul_ps(_mm_shuffle_ps(p, p, 0xAA), m[2]));
            v[i] = _mm_add_ps(r, _mm_mul_ps(_mm_shuffle_ps(p, p, 0xFF), m[3]));
        }
    }
    fsink = _mm_cvtss_f32(v[7]);
}

static void rep_movsd(void *d, const void *s, unsigned n)
{
    __asm__ volatile("rep movsl" : "+D"(d), "+S"(s), "+c"(n) : : "memory");
}
static void rep_stosd(void *d, unsigned v, unsigned n)
{
    __asm__ volatile("rep stosl" : "+D"(d), "+c"(n) : "a"(v) : "memory");
}
static void b_copy(char *buf)
{
    for (int i = 0; i < 600; i++) {
        rep_movsd(buf, buf + (2 << 20), 1 << 18);
        rep_stosd(buf + (1 << 20), i, 1 << 18);
    }
}
static void b_smallcopy(char *buf)
{
    for (unsigned i = 0; i < 6000000; i++) rep_movsd(buf + (i & 1023) * 64, buf + (2 << 20) + (i & 511) * 64, 12);
}

static void b_chase(char *buf)
{
    unsigned *p = (unsigned *)buf;
    const unsigned n = 1 << 20;
    for (unsigned i = 0; i < n; i++) p[i] = (i * 1664525u + 1013904223u) & (n - 1);
    unsigned x = 0;
    for (unsigned i = 0; i < 30000000; i++) x = p[(x + i) & (n - 1)];
    sink = x;
}

static void b_kernel(void)
{
    CRITICAL_SECTION cs;
    InitializeCriticalSection(&cs);
    for (unsigned i = 0; i < 1500000; i++) {
        EnterCriticalSection(&cs);
        sink += i;
        LeaveCriticalSection(&cs);
    }
}
static void b_irql(void)
{
    for (unsigned i = 0; i < 1500000; i++) {
        KIRQL q = KeRaiseIrqlToDpcLevel();
        KfLowerIrql(q);
    }
}
static void b_event(void)
{
    HANDLE e = CreateEvent(NULL, FALSE, FALSE, NULL);
    for (unsigned i = 0; i < 400000; i++) {
        SetEvent(e);
        WaitForSingleObject(e, INFINITE);
    }
    CloseHandle(e);
}

/* the GPU's registers, as a title's Direct3D polls and sets them */
#define REG(a) (*(volatile unsigned *)(0xFD000000u + (a)))
static void b_mmio_mov(void)
{
    for (unsigned i = 0; i < 300000; i++) sink = REG(0x3240);
}
static void b_mmio_cmp(void)
{
    unsigned n = 0, v = 0x12345;
    for (unsigned i = 0; i < 300000; i++) {
        unsigned char e;
        __asm__ volatile("cmpl %1, 0xFD003240\n\tsete %0" : "=q"(e) : "r"(v) : "cc");
        n += e;
    }
    sink = n;
}
static void b_mmio_or(void)
{
    for (unsigned i = 0; i < 300000; i++) __asm__ volatile("orl $0, 0xFD100410" : : : "cc", "memory");
}

static HANDLE ping, pong;
static DWORD __stdcall other(LPVOID arg)
{
    for (unsigned i = 0; i < 100000; i++) {
        WaitForSingleObject(ping, INFINITE);
        SetEvent(pong);
    }
    return 0;
}
static void b_switch(void)
{
    ping = CreateEvent(NULL, FALSE, FALSE, NULL);
    pong = CreateEvent(NULL, FALSE, FALSE, NULL);
    HANDLE t = CreateThread(NULL, 0, other, NULL, 0, NULL);
    for (unsigned i = 0; i < 100000; i++) {
        SetEvent(ping);
        WaitForSingleObject(pong, INFINITE);
    }
    WaitForSingleObject(t, INFINITE);
}

int main(void)
{
    XVideoSetMode(640, 480, 32, REFRESH_DEFAULT);
    char *buf = MmAllocateContiguousMemoryEx(4 << 20, 0, 0xFFFFFFFF, 0, PAGE_READWRITE);
    if (!buf) return 1;
#define RUN(name, call) do { \
        double best = 1e9; \
        for (int k = 0; k < 3; k++) { double t = now_ms(); call; t = now_ms() - t; if (t < best) best = t; } \
        DbgPrint("bench %s %d us\n", name, (int)(best * 1000.0)); \
        debugPrint("%s: %d us\n", name, (int)(best * 1000.0)); \
    } while (0)
    RUN("int", b_int());
    RUN("calls", b_calls());
    RUN("x87", b_x87());
    RUN("sse", b_sse());
    RUN("copy", b_copy(buf));
    RUN("smallcopy", b_smallcopy(buf));
    RUN("chase", b_chase(buf));
    RUN("critical", b_kernel());
    RUN("irql", b_irql());
    RUN("event", b_event());
    RUN("switch", b_switch());
    RUN("mmio_mov", b_mmio_mov());
    RUN("mmio_cmp", b_mmio_cmp());
    RUN("mmio_or", b_mmio_or());
    DbgPrint("bench done\n");
    debugPrint("done\n");
    while (1) Sleep(1000);
}
