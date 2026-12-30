/*
 * hakuX HLE GPU — performance hints (hint.h).
 */
#include "hw/xbox/hle/util/hint.h"

#include "hw/xbox/hle/host.h"
#include "hw/xbox/hle/hle.h"
#include "hw/xbox/hle/prop.h"

#ifdef __ANDROID__
#include <dlfcn.h>
#include <pthread.h>
#include <time.h>
#include <unistd.h>

#define THREADS 4u
#define WINDOW_NS 8000000ll      /* reports this far apart at least: a frame of 120 Hz */
#define GAP_NS    250000000ll    /* longer without a swap: loading or paused, no frame's work */

typedef struct APerformanceHintManager Manager;
typedef struct APerformanceHintSession Session;

static struct {
    /* the threads, by the order they came; n is published last */
    int32_t tid[THREADS];
    clockid_t clk[THREADS];
    unsigned n;
    /* the decode thread's from here on */
    bool init, off;
    Manager *(*get_manager)(void);
    Session *(*create)(Manager *, const int32_t *, size_t, int64_t);
    int (*report)(Session *, int64_t);
    void (*close)(Session *);
    Manager *manager;
    Session *session;
    unsigned session_n;
    int64_t cpu[THREADS], wall;
    uint64_t frames, over;
    int64_t log_t;
} g_hint;

static int64_t clock_ns(clockid_t c)
{
    struct timespec t;
    return clock_gettime(c, &t) == 0 ? (int64_t)t.tv_sec * 1000000000ll + t.tv_nsec : 0;
}

void hle_hint_thread(void)
{
    static pthread_mutex_t mx = PTHREAD_MUTEX_INITIALIZER;
    pthread_mutex_lock(&mx);
    const unsigned n = g_hint.n;
    if (n < THREADS && pthread_getcpuclockid(pthread_self(), &g_hint.clk[n]) == 0) {
        g_hint.tid[n] = (int32_t)gettid();
        __atomic_store_n(&g_hint.n, n + 1, __ATOMIC_RELEASE);
    }
    pthread_mutex_unlock(&mx);
}

static void init(void)
{
    g_hint.init = true;
    char v[PROP_VALUE_MAX];
    hle_prop_get("debug.hakux.hint", v);
    g_hint.off = v[0] ? v[0] == '0' : !hle_host_cpu_hint();
    if (g_hint.off) {
        return;
    }
    void *lib = dlopen("libandroid.so", RTLD_NOW);
    if (lib) {
        *(void **)&g_hint.get_manager = dlsym(lib, "APerformanceHint_getManager");
        *(void **)&g_hint.create = dlsym(lib, "APerformanceHint_createSession");
        *(void **)&g_hint.report = dlsym(lib, "APerformanceHint_reportActualWorkDuration");
        *(void **)&g_hint.close = dlsym(lib, "APerformanceHint_closeSession");
    }
    if (g_hint.get_manager && g_hint.create && g_hint.report && g_hint.close) {
        g_hint.manager = g_hint.get_manager();
    }
    if (!g_hint.manager) {
        g_hint.off = true;
        hle_log("hakuX-hle", "performance hints: this Android has none");
    }
}

void hle_hint_frame(void)
{
    if (!g_hint.init) {
        init();
    }
    if (g_hint.off) {
        return;
    }
    const int64_t now = clock_ns(CLOCK_MONOTONIC), wall = now - g_hint.wall;
    if (wall < WINDOW_NS) {
        return;
    }
    g_hint.wall = now;
    const unsigned n = __atomic_load_n(&g_hint.n, __ATOMIC_ACQUIRE);
    int64_t work = 0;
    for (unsigned i = 0; i < n; i++) {
        const int64_t c = clock_ns(g_hint.clk[i]), d = c - g_hint.cpu[i];
        /* a thread's first window counts from its start: not a frame's */
        if (i < g_hint.session_n && d > work) {
            work = d;
        }
        g_hint.cpu[i] = c;
    }
    if (n != g_hint.session_n) {
        if (g_hint.session) {
            g_hint.close(g_hint.session);
        }
        g_hint.session = g_hint.create(g_hint.manager, g_hint.tid, n, HLE_HINT_TARGET_NS);
        g_hint.session_n = n;
        hle_log("hakuX-hle", "performance hints: %s for %u threads", g_hint.session ? "a session" : "refused", n);
        if (!g_hint.session) {
            g_hint.off = true;
        }
        return;
    }
    const int64_t scaled = wall < GAP_NS ? hle_hint_scaled(work, wall) : 0;
    if (!scaled) {
        return;
    }
    g_hint.report(g_hint.session, scaled);
    g_hint.frames++;
    g_hint.over += scaled > HLE_HINT_TARGET_NS;
    if (now - g_hint.log_t > 30000000000ll) {
        if (g_hint.log_t) {
            hle_log("hakuX-hle", "performance hints: %llu frames, %llu over the target",
                    (unsigned long long)g_hint.frames, (unsigned long long)g_hint.over);
        }
        g_hint.log_t = now;
        g_hint.frames = g_hint.over = 0;
    }
}

#else
void hle_hint_thread(void) {}
void hle_hint_frame(void) {}
#endif
