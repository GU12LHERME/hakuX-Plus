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

/* a game's own kind of code: scalar floats of structures through pointers
 * (bodies moved and tested against planes), and short blocks full of
 * branches, calls and the stack (a sorted tree walked, a list relinked) */
typedef struct { float pos[3], vel[3], acc[3], radius, mass, drag; unsigned flags; void *next; } Body;
typedef struct { float n[3], d; } Plane;
static Body bodies[256];
static Plane planes[6];
static __attribute__((noinline)) float side(const Plane *p, const Body *b)
{
    return p->n[0] * b->pos[0] + p->n[1] * b->pos[1] + p->n[2] * b->pos[2] - p->d - b->radius;
}
static __attribute__((noinline)) void step(Body *b, float dt)
{
    for (int k = 0; k < 3; k++) {
        b->vel[k] += (b->acc[k] * b->mass - b->vel[k] * b->drag) * dt;
        b->pos[k] += b->vel[k] * dt;
    }
    b->flags = 0;
    for (int p = 0; p < 6; p++) {
        if (side(&planes[p], b) > 0.0f) {
            const float v = b->vel[0] * planes[p].n[0] + b->vel[1] * planes[p].n[1] + b->vel[2] * planes[p].n[2];
            if (v > 0.0f) for (int k = 0; k < 3; k++) b->vel[k] -= 2.0f * v * planes[p].n[k];
            b->flags |= 1u << p;
        }
    }
}
static void b_floats(void)
{
    for (int i = 0; i < 256; i++) {
        Body *b = &bodies[i];
        for (int k = 0; k < 3; k++) {
            b->pos[k] = (float)((i * 37 + k * 11) % 90) * 0.1f - 4.5f;
            b->vel[k] = (float)((i * 13 + k * 7) % 20) * 0.1f - 1.0f;
            b->acc[k] = k == 1 ? -9.8f : 0.0f;
        }
        b->radius = 0.25f; b->mass = 1.0f; b->drag = 0.05f;
    }
    for (int p = 0; p < 6; p++) {
        for (int k = 0; k < 3; k++) planes[p].n[k] = k == p / 2 ? (p & 1 ? -1.0f : 1.0f) : 0.0f;
        planes[p].d = 5.0f;
    }
    for (unsigned t = 0; t < 1500; t++) for (int i = 0; i < 256; i++) step(&bodies[i], 1.0f / 60.0f);
    fsink = bodies[9].pos[1];
}

typedef struct Node { unsigned key, hits; struct Node *kid[2], *prev, *next; } Node;
static Node nodes[4096];
static __attribute__((noinline)) Node *find(Node *n, unsigned key)
{
    while (n) {
        if (n->key == key) { n->hits++; return n; }
        n = n->kid[key > n->key];
    }
    return 0;
}
static __attribute__((noinline)) void front(Node *head, Node *n)
{
    if (head->next == n) return;
    n->prev->next = n->next;
    if (n->next) n->next->prev = n->prev;
    n->next = head->next; n->prev = head;
    if (n->next) n->next->prev = n;
    head->next = n;
}
static Node *build(int lo, int hi)
{
    if (lo > hi) return 0;
    const int m = (lo + hi) / 2;
    Node *n = &nodes[m];
    n->key = (unsigned)m * 7; n->hits = 0;
    n->kid[0] = build(lo, m - 1); n->kid[1] = build(m + 1, hi);
    return n;
}
static void b_branches(void)
{
    static Node head;
    Node *root = build(1, 4095), *last = &head;
    head.next = 0;
    for (int i = 1; i < 4096; i++) { last->next = &nodes[i]; nodes[i].prev = last; nodes[i].next = 0; last = &nodes[i]; }
    unsigned x = 99, n = 0;
    for (unsigned i = 0; i < 1000000; i++) {
        x = x * 1664525u + 1013904223u;
        const unsigned key = (x >> 12) % 28672;
        Node *f = find(root, key);
        if (f) { front(&head, f); n += f->hits & 1; } else if (key & 1) n++; else n ^= key;
    }
    sink = n;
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
    RUN("floats", b_floats());
    RUN("branches", b_branches());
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
