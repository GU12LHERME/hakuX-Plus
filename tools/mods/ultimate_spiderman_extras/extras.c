/* Ultimate Spider-Man (Xbox, USA): the extras of hakuX Plus in the game's own pause menu (Options): time and weather,
 * falling rain, a run on R1 (Black) with its effect, the modern camera, the city's limits and a few switches.
 * Built to fixed addresses, in place of functions of the graphics library that nothing calls (mk.py makes the mod.txt). */
typedef unsigned u32; typedef unsigned char u8; typedef short s16;
#define A(a) asm(a)
#define G32(a) (*(volatile u32 *)(a))
#define G8(a) (*(volatile u8 *)(a))
#define GF(a) (*(volatile float *)(a))
#define R1 __attribute__((regparm(1)))
#define R2 __attribute__((regparm(2)))
#define CC __attribute__((used, regparm(3)))

typedef struct { float x, y, z; } V3;
typedef struct { const char *lab, *v[5]; u8 n, sh; } Opt;
typedef struct { u32 a; u32 len; const char *s; u32 b; } MStr;
/* 0xD4 bytes of the game's data that its start writes once (what the video chip can do) and nothing reads */
struct St {
    u32 magic;
    float run, t, dt, calm;
    V3 hp, hv, cp, cv;
    u32 menu, seed;
    MStr str;
    u8 page, city, hud, last, fx, ground;
};
extern struct St st;
#define MAGIC 0x50756B68u

/* ---- what is chosen: in bytes of the game's settings that it saves and never uses */
enum { TIME, RAIN, DIST, FIGHT, BLUR, HUD, RUN, FX, CITY, GOD, ALL, N };
#define KT 0xF0
#define KD 0xF1
static const Opt opts[N];
static u8 *set(void)
{
    u32 g = G32(0x507844);
    return g ? (u8 *)G32(g + 0xC0) : 0;
}
static u32 bits(const u8 *s)
{
    u32 v = *(const u32 *)(s + 0x47C);
    return (u8)(v ^ v >> 8 ^ v >> 16 ^ v >> 24) == 0x6D ? v & 0xFFFFFF : 0;
}
static __attribute__((noinline)) u32 get(u32 o)
{
    const u8 *s = set();
    u32 v = 0, n = opts[o].n, sh = opts[o].sh;
    if (s) {
        if (sh == KT) {
            v = (s[0x39B] ^ 0xA5) == s[0x39A] ? s[0x39A] : 0;
        } else if (sh == KD) {
            v = (s[0x3C7] ^ 0x5A) == s[0x3BB] ? s[0x3BB] : 0;
        } else {
            v = bits(s) >> sh & (n > 2 ? 3 : 1);
        }
    }
    return v < n ? v : 0;
}
static void put(u32 o, u32 v)
{
    u8 *s = set();
    u32 sh = opts[o].sh;
    if (sh == KT) {
        s[0x39A] = v;
        s[0x39B] = v ^ 0xA5;
    } else if (sh == KD) {
        s[0x3BB] = v;
        s[0x3C7] = v ^ 0x5A;
    } else {
        u32 b = (bits(s) & ~((opts[o].n > 2 ? 3u : 1u) << sh)) | v << sh;
        *(u32 *)(s + 0x47C) = b | (u32)(u8)(b ^ b >> 8 ^ b >> 16 ^ 0x6D) << 24;
    }
}

const u8 tod[5] = { 0, 0, 3, 1, 2 };
/* what the code outside the tick looks at, and the game's own switches: on, they are kept; off, put back once */
static __attribute__((noinline)) void apply(u32 o, int off)
{
    u32 dev = G32(0x51812C), v = get(o);
    if (o == TIME) {
        u32 w = v ? tod[v] + 1u : G8(0x50784A);     /* (+1: the one the game last asked for) */
        if (off && w) {
            ((void (*)(u32))0x13D00)(w - 1);
        }
    } else if (o == CITY) {
        st.city = !v;
    } else if (o == HUD) {
        st.hud = v;
    } else if (o >= FIGHT && (v || off)) {
        u32 a = o == FIGHT ? dev + 0x90 : o == BLUR ? dev + 0x58 : o == ALL ? dev + 0x99 : o == GOD ? 0x5073B0 : 0;
        if (a && dev) {
            G8(a) = v;
        }
    }
}

static __attribute__((noinline)) void init(void)
{
    if (st.magic != MAGIC) {
        u32 *p = (u32 *)&st;
        for (u32 i = 0; i < sizeof(st) / 4; i++) {
            p[i] = 0;
        }
        st.magic = MAGIC;
        st.dt = 1 / 60.f;
    }
}

static inline float fabs_(float a) { return __builtin_fabsf(a); }
static inline float min_(float a, float b) { return a < b ? a : b; }
static inline float max_(float a, float b) { return a > b ? a : b; }
static inline float sqrt_(float a) { float r; asm("sqrtss %1,%0" : "=x"(r) : "x"(a)); return r; }
static inline float floor_(float a)
{
    int i = (int)a;
    float f = (float)i;
    return f > a ? f - 1 : f;
}

/* ---- each step of the camera that follows the hero: cam's field of view is at +0xC4; d2, the square of how far he went */
CC void tick(u8 *cam, u32 dtbits, u32 d2bits)
{
    union { u32 u; float f; } dtu = { dtbits }, d2u = { d2bits };
    float dt = dtu.f, k, want = 0;
    u32 hero = G32(G32(0x507490) + 0x230), pad = G32(0x5180E0), phys, run = get(RUN);
    init();
    for (u32 o = FIGHT; o < N; o++) {
        apply(o, 0);
    }
    if (!(dt > .0005f)) {
        return;
    }
    st.dt = dt;
    st.fx = !get(FX);
    st.ground = 0;
    if (hero && (phys = G32(hero + 0x8C))) {
        const V3 *p = (const V3 *)(G32(hero + 0x14) + 0x30);
        V3 v = { p->x - st.hp.x, p->y - st.hp.y, p->z - st.hp.z };
        float s = min_(1, dt * 12) / dt, d = v.x * v.x + v.y * v.y + v.z * v.z;
        st.ground = G32(phys + 0xC) == 1;
        st.hp = *p;
        if (d > 25.f) {                         /* (put somewhere else) */
            s = 0;
        }
        k = 1 - min_(1, dt * 12);
        st.hv.x = st.hv.x * k + v.x * s;
        st.hv.y = st.hv.y * k + v.y * s;
        st.hv.z = st.hv.z * k + v.z * s;
        if (run != 2 && st.ground && pad && (pad = G32(pad + 4))) {
            float x = *(s16 *)(pad + 0x16), y = *(s16 *)(pad + 0x18);
            if (G8(pad + 0x12) > 0x1E && x * x + y * y > 18000.f * 18000.f) {
                want = 1;
            }
        }
    }
    st.run += (want - st.run) * min_(1, dt * (want > st.run ? 5.f : 9.f));
    /* the lens: 76 degrees up to a run, 90 at 44 m/s, and a little more in the run on R1 */
    k = max_(0, sqrt_(d2u.f) / dt - 9.f) * .00698132f;
    k = min_(k, .2443461f) + 1.32645023f + st.run * .11f;
    *(float *)(cam + 0xC4) += (k - *(float *)(cam + 0xC4)) * min_(1, dt * (1.8f + 2.f * st.run));
}

/* ---- the run: how much faster the hero's clip plays (0) and carries him (1) while he walks or runs on the ground */
__attribute__((used, cdecl)) float runf(const u32 *mc, u32 which)
{
    static const float by[2][2] = { { .28f, .28f }, { .5f, .6f } };
    u32 r;
    if (st.magic != MAGIC || st.run < .01f || G32(mc[1] + 0x6C) != G32(G32(0x507490) + 0x230) || (r = get(RUN)) > 1) {
        return 1;
    }
    return 1 + st.run * by[r][which];
}

CC u32 distk(void) { return get(DIST); }
CC u32 timek(void) { return get(TIME); }

/* ---- the pause menu's Options: row 7 turns the page; on the pages of the mods, rows 2 to 6 are theirs */
static const u8 pages[3][5] = { { TIME, N, N, N, N }, { RAIN, DIST, FIGHT, BLUR, HUD }, { RUN, FX, CITY, GOD, ALL } };
static u32 what(u32 row)
{
    init();
    return row - 2 < 5 ? pages[st.page][row - 2] : N;
}
static const char z_more[] = "MORE OPTIONS", z_pg[3][8] = { "PRESS A", "1 OF 2", "2 OF 2" };
CC const char *label(u32 row, const char *game)
{
    u32 o = what(row);
    return row == 7 ? z_more : o < N ? opts[o].lab : game;
}
CC MStr *value(u32 row)
{
    u32 o = what(row), n = 0;
    const char *s;
    if (row == 7) {
        s = z_pg[st.page];
    } else if (o < N) {
        s = opts[o].v[get(o)];
    } else {
        return 0;
    }
    while (s[n]) {
        n++;
    }
    st.str.len = n;
    st.str.s = s;
    return &st.str;
}
static void refresh(u32 menu)
{
    asm volatile("call *%0" : : "r"(0x1DB1E0), "D"(menu) : "eax", "ecx", "edx", "memory", "cc");
}
CC int next(u32 row, int left)
{
    u32 o = what(row), n;
    if (row == 7) {
        st.page = (st.page + (left ? 2 : 1)) % 3u;
        refresh(st.menu);
        return 1;
    }
    if (o >= N) {
        return 0;
    }
    if (set()) {
        n = opts[o].n;
        put(o, (get(o) + (left ? n - 1 : 1)) % n);
        apply(o, 1);
    }
    return 1;
}
CC void opened(u32 menu)
{
    init();
    st.menu = menu;
    st.page = 0;
    refresh(menu);
}

/* ---- the rain and the wind of the run: streaks drawn in the world, each found again every frame from its number */
typedef struct { float x, y, z; u32 c, uv[2]; } Vtx;
typedef struct { const float *m; u32 *p, *head; u32 n; } Pen;
#define BATCH 80
static void close_(Pen *e)
{
    if (e->n) {
        *e->head = 0x40001818u | e->n * 24 << 18;
        e->p[0] = 0x417FC;
        e->p[1] = 0;
        ((void __attribute__((stdcall)) (*)(u32 *))0x40A070)(e->p + 2);
        e->n = 0;
    }
}
static inline u32 rnd(void)
{
    return (st.seed = st.seed * 1664525u + 1013904223u) >> 8;
}
#define RF() (rnd() * (1 / 16777216.f))
static __attribute__((noinline)) int point(const float *m, float x, float y, float z, float *o)
{
    float w = x * m[3] + y * m[7] + z * m[11] + m[15], i;
    if (!(w > max_(.45f, GF(G32(0x4E5B10) + 0x3C4)))) {     /* (nothing nearer than the picture's near side) */
        return 0;
    }
    i = 1 / w;
    o[0] = (x * m[0] + y * m[4] + z * m[8] + m[12]) * i;
    o[1] = (x * m[1] + y * m[5] + z * m[9] + m[13]) * i;
    o[2] = (x * m[2] + y * m[6] + z * m[10] + m[14]) * i;
    o[3] = i;
    return o[0] > -40 && o[0] < 680 && o[1] > -60 && o[1] < 540;
}
/* from a to b (a light: how light at a, at b, of 255), wide metres, no thinner than a point of the 640x480 */
static __attribute__((noinline)) void streak(Pen *e, const V3 *a, const V3 *b, float wide, u32 rgb, float la, float lb)
{
    float p[4], q[4], dx, dy, l, h, g;
    u32 ca, cb;
    Vtx *v;
    if (!point(e->m, a->x, a->y, a->z, p) || !point(e->m, b->x, b->y, b->z, q)) {
        return;
    }
    dx = q[0] - p[0];
    dy = q[1] - p[1];
    l = sqrt_(dx * dx + dy * dy);
    h = wide * 210 * p[3];
    g = 1;
    if (h < .5f) {                              /* thinner than a point: a point, and lighter */
        g = max_(h * 2, .35f);
        h = .5f;
    }
    if (l < .01f) {
        return;
    }
    h /= l;
    dx *= h;
    dy *= h;
    ca = rgb | (u32)(la * g) << 24;
    cb = rgb | (u32)(lb * g) << 24;
    if (!e->n) {
        u32 *b = ((u32 *__attribute__((stdcall)) (*)(u32))0x40A010)(BATCH * 24 + 8);
        b[0] = 0x417FC;
        b[1] = 8;
        e->head = b + 2;
        e->p = b + 3;
    }
    v = (Vtx *)e->p;
    v[0].x = p[0] - dy; v[0].y = p[1] + dx; v[0].z = p[2]; v[0].c = ca;
    v[1].x = p[0] + dy; v[1].y = p[1] - dx; v[1].z = p[2]; v[1].c = ca;
    v[2].x = q[0] + dy; v[2].y = q[1] - dx; v[2].z = q[2]; v[2].c = cb;
    v[3].x = q[0] - dy; v[3].y = q[1] + dx; v[3].z = q[2]; v[3].c = cb;
    for (u32 i = 0; i < 4; i++) {
        v[i].uv[0] = v[i].uv[1] = 0;
    }
    e->p += 24;
    if (++e->n == BATCH) {
        close_(e);
    }
}
/* p, in the box of side l whose middle is c */
static inline float wrap(float p, float c, float l)
{
    p = (p - c) / l;
    return c + (p - floor_(p + .5f)) * l;
}
static int raining(void)
{
    u32 r = get(RAIN);
    return !G8(0x507597) && (r == 1 || (!r && get(TIME) == 4));     /* (0x507597: the camera is indoors) */
}
__attribute__((used, cdecl)) void draw(void)
{
    u32 s = G32(0x4E5B10);
    const float *w = (const float *)(s + 0x150), t = st.t;
    Pen e;
    e.m = (const float *)(s + 0x190);
    e.n = 0;
    if (G32(0x4E5C4C)) {
        ((void __attribute__((stdcall)) (*)(u32))0x4030E0)(0);
        G32(0x4E5C4C) = 0;
    }
    ((void __attribute__((thiscall)) (*)(u32, u32, u32, u32))0x302F70)(0x4E5BA0, 2, 0, 0x80);
    ((void (*)(u32))0x2F6140)(0x4E64D0);
    ((void (*)(u32))0x2F6120)(0x4E64E8);
    G32(0x4E5EF8) = G32(0x4E5EFC) = G32(0x4E5F00) = 0;
    ((void __attribute__((stdcall)) (*)(u32, u32, u32))0x407730)(0, 0, 0);
    st.seed = 7;
    if (raining()) {
        for (u32 i = 0; i < 980; i++) {
            /* 240 near, 740 far */
            float l = i < 240 ? 9.f : 27.f, f = l * .38f, vy = -15.f - 5.f * RF(), q, r, al;
            V3 a, b;
            float cx = st.cp.x + w[2] * f, cy = st.cp.y + w[6] * f, cz = st.cp.z + w[10] * f;
            a.x = wrap(RF() * l + 1.9f * t, cx, l);
            a.y = wrap(RF() * l + vy * t, cy, l);
            a.z = wrap(RF() * l + 1.1f * t, cz, l);
            q = .042f;
            b.x = a.x + (1.9f - st.cv.x * .55f) * q;
            b.y = a.y + (vy - st.cv.y * .55f) * q;
            b.z = a.z + (1.1f - st.cv.z * .55f) * q;
            /* none is seen to appear: lighter towards the sides of the box */
            r = max_(max_(fabs_(a.x - cx), fabs_(a.y - cy)), fabs_(a.z - cz)) / (l * .5f);
            al = min_(1, (1 - r) * 4) * (i < 240 ? 110.f : 150.f);
            streak(&e, &a, &b, i < 240 ? .0045f : .012f, 0xC4CEDA, al * .15f, al);
        }
        if (st.ground) {                        /* and its splashes around the hero */
            for (u32 i = 0; i < 130; i++) {
                float ph = RF() + t * 2.6f, n = floor_(ph), z, h;
                V3 a, b;
                u32 k = st.seed;
                ph -= n;
                st.seed = k * 31 + (u32)(int)n * 2654435761u;
                a.x = wrap(RF() * 18, st.hp.x, 18);
                a.z = wrap(RF() * 18, st.hp.z, 18);
                z = RF() * 6.2832f;
                st.seed = k;
                a.y = b.y = st.hp.y - .93f;
                h = .02f + .06f * ph;
                /* the ring, seen from the side: a short line across the view */
                b.x = a.x + w[0] * h; b.z = a.z + w[8] * h;
                a.x -= w[0] * h; a.z -= w[8] * h;
                streak(&e, &a, &b, .008f, 0xD2DAE4, 170 * (1 - ph), 170 * (1 - ph));
                /* and the drop that jumps */
                if (ph < .6f) {
                    a.x = b.x = (a.x + b.x) * .5f + (z - 3.1f) * .012f * ph;
                    a.z = b.z = (a.z + b.z) * .5f;
                    b.y += .30f * ph * (.6f - ph) * 2.2f + .012f;
                    a.y = b.y + .035f;
                    streak(&e, &a, &b, .006f, 0xDCE4EE, 60, 190 * (1 - ph));
                }
            }
        }
    }
    if (st.fx && st.run > .03f) {               /* the wind of the run: most of it near the ground */
        for (u32 i = 0; i < 120; i++) {
            V3 a, b;
            float y = RF(), r, al, q = .04f + .06f * RF();
            a.x = wrap(RF() * 9, st.hp.x, 9);
            a.z = wrap(RF() * 9, st.hp.z, 9);
            a.y = b.y = st.hp.y - .88f + 2.3f * y * y;
            b.x = a.x - st.hv.x * q;
            b.z = a.z - st.hv.z * q;
            r = max_(fabs_(a.x - st.hp.x), fabs_(a.z - st.hp.z)) / 4.5f;
            al = min_(1, (1 - r) * 3) * st.run * 170;
            streak(&e, &a, &b, .008f, 0xE6ECF4, al, 0);
        }
    }
    close_(&e);
}
extern const u32 nodevt[2];
CC void scene(void)
{
    u32 s = G32(0x4E5B10), g = G32(0x507844), *n;
    const float *w = (const float *)(s + 0x150);
    V3 c;
    float d;
    init();
    if (!g || !G8(g + 0x168)) {                 /* (no game is being played) */
        return;
    }
    if (!G8(g + 0x16C)) {                       /* (not paused) */
        st.t += st.dt;
        if (st.t > 2048) {
            st.t = 0;
        }
    }
    if (!s || !(raining() || (st.fx && st.run > .03f))) {
        return;
    }
    if (G8(s + 0x3B8)) {
        ((void (*)(u32))0x2FF670)(0);
    }
    c.x = -(w[12] * w[0] + w[13] * w[1] + w[14] * w[2]);
    c.y = -(w[12] * w[4] + w[13] * w[5] + w[14] * w[6]);
    c.z = -(w[12] * w[8] + w[13] * w[9] + w[14] * w[10]);
    d = 1 / st.dt;
    st.cv.x = (c.x - st.cp.x) * d;
    st.cv.y = (c.y - st.cp.y) * d;
    st.cv.z = (c.z - st.cp.z) * d;
    if (st.cv.x * st.cv.x + st.cv.y * st.cv.y + st.cv.z * st.cv.z > 70.f * 70.f) {     /* (a cut) */
        st.cv.x = st.cv.y = st.cv.z = 0;
    }
    st.cp = c;
    n = (u32 *)((G32(0x4E5B1C) + 15) & ~15u);
    G32(0x4E5B1C) = (u32)(n + 4);
    n[0] = (u32)nodevt;
    n[1] = G32(s + 0x308);
    n[2] = 0;                                   /* (the nearest: drawn after the rest) */
    G32(s + 0x308) = (u32)n;
    G32(s + 0x310)++;
}

static const Opt opts[N] = {
    [TIME]  = { "TIME AND WEATHER", { "STORY", "DAY", "SUNSET", "NIGHT", "STORMY" }, 5, KT },
    [RAIN]  = { "RAIN", { "WITH STORMY", "ALWAYS", "NEVER" }, 3, 0 },
    [DIST]  = { "CAMERA DISTANCE", { "NORMAL", "CLOSE", "FAR" }, 3, KD },
    [FIGHT] = { "FIGHT CAMERA", { "NORMAL", "FREE" }, 2, 2 },
    [BLUR]  = { "SCREEN BLUR", { "ON", "OFF" }, 2, 3 },
    [HUD]   = { "INDICATORS", { "ON", "OFF" }, 2, 4 },
    [RUN]   = { "RUN WITH R1", { "FAST", "VERY FAST", "OFF" }, 3, 5 },
    [FX]    = { "RUN EFFECT", { "ON", "OFF" }, 2, 7 },
    [CITY]  = { "WHOLE CITY OPEN", { "YES", "NO" }, 2, 8 },
    [GOD]   = { "NO DAMAGE", { "OFF", "ON" }, 2, 9 },
    [ALL]   = { "ALL COSTUMES", { "OFF", "ON" }, 2, 10 },
};
_Static_assert(__builtin_offsetof(struct St, page) == 0x5C && __builtin_offsetof(struct St, hud) == 0x5E && sizeof(struct St) <= 0xD4, "St");
