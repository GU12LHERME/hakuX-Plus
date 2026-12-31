/* hakuX HLE GPU (hakuX Plus) — see vsh_z.h. Pure. */
#include "hw/xbox/hle/shader/vsh_z.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "hw/xbox/hle/shader/vsh.h"
#include "subprojects/nv2a_vsh_cpu/src/nv2a_vsh_disassembler.h"

/* A component's value: a node, minus one in the sign (0: none) */
typedef int Ref;

enum { N_ZERO, N_ONE, N_INPUT, N_CONST, N_MUL, N_ADD, N_RCP, N_OTHER };

typedef struct Node {
    uint8_t op;
    uint8_t comp;           /* INPUT, CONST: the component; else the result's */
    uint8_t slot, ilu;      /* the operation whose result it is */
    uint8_t part;           /* a step inside one operation: no register holds it */
    uint8_t rel, a0;        /* CONST: c[A0 + reg], A0 as the a0-th ARL left it */
    uint8_t reg;
    Ref a, b;
} Node;

typedef struct Ctx {
    Node *n;
    int nn, max;
    Ref r[13][4];           /* R0..R11, R12 (oPos) */
    uint8_t a0, a0_slot[256];
    HleVshZ *z;
    size_t len;
    bool full;
    int budget;
} Ctx;

static const char k_sw[4] = { 'x', 'y', 'z', 'w' };

static Ref add_node(Ctx *c, Node n)
{
    if (c->nn >= c->max) {
        c->full = true;
        return 1;
    }
    c->n[c->nn++] = n;
    return c->nn;
}

static const Node *at(const Ctx *c, Ref r)
{
    return &c->n[abs(r) - 1];
}

static bool is_const(const Ctx *c, Ref r)
{
    const uint8_t op = at(c, r)->op;
    return op == N_CONST || op == N_ONE || op == N_ZERO;
}

static bool is_zero(const Ctx *c, Ref r)
{
    return at(c, r)->op == N_ZERO;
}

/* The same value but for the sign */
static bool same(const Ctx *c, Ref x, Ref y, int depth)
{
    if (abs(x) == abs(y)) {
        return true;
    }
    const Node *a = at(c, x), *b = at(c, y);
    if (a->op != b->op) {
        return false;
    }
    switch (a->op) {
    case N_ZERO: case N_ONE:
        return true;
    case N_INPUT:
        return a->reg == b->reg && a->comp == b->comp;
    case N_CONST:
        return a->reg == b->reg && a->comp == b->comp && a->rel == b->rel && (!a->rel || a->a0 == b->a0);
    case N_MUL: case N_ADD:         /* computed twice: the same operands in their order */
        return depth > 0 && (a->a > 0) == (b->a > 0) && (a->b > 0) == (b->b > 0) &&
               same(c, a->a, b->a, depth - 1) && same(c, a->b, b->b, depth - 1);
    case N_RCP:
        return depth > 0 && (a->a > 0) == (b->a > 0) && same(c, a->a, b->a, depth - 1);
    default:
        return false;
    }
}

static bool equal(const Ctx *c, Ref x, Ref y)
{
    return (x > 0) == (y > 0) && same(c, x, y, 8);
}

/* The operands' components */
static Ref read_in(Ctx *c, const Nv2aVshInput *in, unsigned comp)
{
    const unsigned s = in->swizzle[comp] & 3;
    Ref r;
    switch (in->type) {
    case NV2ART_TEMPORARY:
        r = in->index <= 12 ? c->r[in->index][s] : 1;
        break;
    case NV2ART_INPUT:
        r = add_node(c, (Node){ .op = N_INPUT, .reg = in->index & 15, .comp = (uint8_t)s });
        break;
    case NV2ART_CONTEXT:
        r = add_node(c, (Node){ .op = N_CONST, .comp = (uint8_t)s, .rel = in->is_relative, .a0 = c->a0,
                                .reg = (uint8_t)(in->is_relative ? in->index : in->index % 192) });
        break;
    default:
        return 1;                           /* the zero node */
    }
    return in->is_negated ? -r : r;
}

static Ref mul(Ctx *c, Ref a, Ref b, Node at_)
{
    if (is_zero(c, a) || is_zero(c, b)) {
        return 1;
    }
    at_.op = N_MUL;
    at_.a = a;
    at_.b = b;
    return add_node(c, at_);
}

static Ref add(Ctx *c, Ref a, Ref b, Node at_)
{
    if (is_zero(c, a)) {
        return b;
    }
    if (is_zero(c, b)) {
        return a;
    }
    at_.op = N_ADD;
    at_.a = a;
    at_.b = b;
    return add_node(c, at_);
}

/* Component comp of an operation's result */
static Ref eval(Ctx *c, const Nv2aVshOperation *o, unsigned slot, bool ilu, unsigned comp)
{
#define IN(i, k) read_in(c, &o->inputs[i], (k))
    Node res = { .slot = (uint8_t)slot, .ilu = ilu, .comp = (uint8_t)comp };
    Node part = res;
    part.part = 1;
    switch (o->opcode) {
    case NV2AOP_MOV:
        return IN(0, comp);
    case NV2AOP_MUL:
        return mul(c, IN(0, comp), IN(1, comp), res);
    case NV2AOP_ADD:
        return add(c, IN(0, comp), IN(1, comp), res);
    case NV2AOP_MAD:
        return add(c, mul(c, IN(0, comp), IN(1, comp), part), IN(2, comp), res);
    case NV2AOP_DP3: case NV2AOP_DP4: case NV2AOP_DPH: {
        const unsigned n = o->opcode == NV2AOP_DP3 ? 3 : 4;
        Ref s = 1;
        for (unsigned i = 0; i < n; i++) {
            Ref p = i == 3 && o->opcode == NV2AOP_DPH ? IN(1, 3) : mul(c, IN(0, i), IN(1, i), part);
            s = add(c, s, p, i == n - 1 ? res : part);
        }
        return s;
    }
    case NV2AOP_RCP: case NV2AOP_RCC:
        res.op = N_RCP;
        res.a = IN(0, 0);
        return add_node(c, res);
    default:
        res.op = N_OTHER;
        return add_node(c, res);
    }
#undef IN
}

/* ---- the text ---- */

static bool put(Ctx *c, const char *fmt, ...)
{
    const size_t cap = sizeof(c->z->expr);
    va_list ap;
    va_start(ap, fmt);
    const int n = vsnprintf(c->z->expr + c->len, cap - c->len, fmt, ap);
    va_end(ap);
    if (n < 0 || c->len + (size_t)n >= cap) {
        c->budget = 0;
        return false;
    }
    c->len += (size_t)n;
    return true;
}

/* A node read as a number, sign apart: false when none of the program's
 * registers held it */
static bool name(Ctx *c, Ref r, char *s, size_t cap)
{
    const Node *n = at(c, r);
    HleVshZ *z = c->z;
    unsigned i;
    switch (n->op) {
    case N_ZERO:
        snprintf(s, cap, "0.0");
        return true;
    case N_ONE:
        snprintf(s, cap, "1.0");
        return true;
    case N_INPUT:
        snprintf(s, cap, "v%u.%c", n->reg, k_sw[n->comp]);
        return true;
    case N_CONST:
        if (!n->rel) {
            snprintf(s, cap, "c[%u].%c", n->reg, k_sw[n->comp]);
            return true;
        }
        if (!n->a0) {                       /* A0 before any ARL */
            snprintf(s, cap, "c[%u].%c", n->reg < 192 ? n->reg : 191, k_sw[n->comp]);
            return true;
        }
        for (i = 0; i < z->narl && z->arl[i] != c->a0_slot[n->a0]; i++) {
        }
        if (i == HLE_VSHZ_CAPS) {
            return false;
        }
        if (i == z->narl) {
            z->arl[z->narl++] = c->a0_slot[n->a0];
        }
        snprintf(s, cap, "cr(za%u + %u).%c", i, n->reg, k_sw[n->comp]);
        return true;
    default:
        if (n->part) {
            return false;
        }
        for (i = 0; i < z->ncap && (z->cap[i].slot != n->slot || z->cap[i].ilu != n->ilu ||
                                    z->cap[i].comp != n->comp); i++) {
        }
        if (i == HLE_VSHZ_CAPS) {
            return false;
        }
        if (i == z->ncap) {
            z->cap[z->ncap].slot = n->slot;
            z->cap[z->ncap].ilu = n->ilu;
            z->cap[z->ncap++].comp = n->comp;
        }
        snprintf(s, cap, "zc%u", i);
        return true;
    }
}

/* W less Z (zd, vsh_z.h) as text, z and w times their signs. The subtraction goes
 * down the two trees while they are alike, to where only constants differ. */
static bool diff(Ctx *c, Ref z, Ref w)
{
    char a[48], b[48];
    if (--c->budget <= 0) {
        return false;
    }
    const Node *nz = at(c, z), *nw = at(c, w);
    const int sz = z < 0 ? -1 : 1, sw = w < 0 ? -1 : 1;
    if (is_zero(c, z) && is_zero(c, w)) {
        return put(c, "0.0");
    }
    if (is_const(c, z) && is_const(c, w)) {
        return name(c, z, a, sizeof(a)) && name(c, w, b, sizeof(b)) &&
               put(c, "zd(zk, %s%s, %s%s)", sw < 0 ? "-" : "", b, sz < 0 ? "-" : "", a);
    }
    if (equal(c, z, w)) {
        return name(c, w, a, sizeof(a)) && put(c, "(zd(zk, 1.0, 1.0) * %s%s)", sw < 0 ? "-" : "", a);
    }
    const size_t len = c->len;
    const unsigned ncap = c->z->ncap, narl = c->z->narl;
#define UNDO() (c->len = len, c->z->ncap = ncap, c->z->narl = narl, false)
    if (nz->op == N_MUL && nw->op == N_MUL) {       /* a common factor out */
        for (int k = 0; k < 8; k++) {               /* (one that varies first) */
            const Ref fz = k & 1 ? nz->b : nz->a, oz = k & 1 ? nz->a : nz->b;
            const Ref fw = k & 2 ? nw->b : nw->a, ow = k & 2 ? nw->a : nw->b;
            if (is_const(c, fz) != (k >= 4) || !same(c, fz, fw, 8)) {
                continue;
            }
            const int gz = sz * (fz < 0 ? -1 : 1), gw = sw * (fw < 0 ? -1 : 1);
            if ((name(c, fz, a, sizeof(a)) && put(c, "(%s * ", a) && diff(c, gz * oz, gw * ow) && put(c, ")")) ||
                UNDO()) {
                return true;
            }
        }
    }
    /* a factor against itself: f * k and f * 1 */
    if (nz->op == N_MUL && nw->op != N_ADD && nw->op != N_MUL && !is_const(c, w)) {
        for (int k = 0; k < 2; k++) {
            const Ref f = k ? nz->b : nz->a, o = k ? nz->a : nz->b;
            if (!is_const(c, o) || !same(c, f, w, 8)) {
                continue;
            }
            const int g = sz * (f < 0 ? -1 : 1);
            if ((name(c, w, a, sizeof(a)) && put(c, "(%s * ", a) && diff(c, g * o, sw * 2) && put(c, ")")) || UNDO()) {
                return true;
            }
        }
    }
    if (nz->op == N_ADD && nw->op == N_ADD) {       /* term by term */
        for (int k = 0; k < 2; k++) {
            if ((put(c, "(") && diff(c, sz * nz->a, sw * (k ? nw->b : nw->a)) && put(c, " + ") &&
                 diff(c, sz * nz->b, sw * (k ? nw->a : nw->b)) && put(c, ")")) || UNDO()) {
                return true;
            }
        }
    }
    if (is_zero(c, w) && nz->op == N_MUL && (is_const(c, nz->a) || is_const(c, nz->b))) {   /* a term W has none like */
        return (name(c, nz->a, a, sizeof(a)) && name(c, nz->b, b, sizeof(b)) &&
                put(c, "(zd(zk, 0.0, %s1.0) * (%s * %s))", sz * (nz->a < 0 ? -1 : 1) * (nz->b < 0 ? -1 : 1) < 0 ? "-" : "", a, b)) ||
               UNDO();
    }
    if (nz->op == N_ADD && (is_zero(c, w) || (!nw->part && !is_const(c, w)))) {
        /* W is one of the numbers Z is made of (a projection's eye z), or
         * nothing: it goes with one of the terms */
        for (int k = 0; k < (is_zero(c, w) ? 1 : 2); k++) {
            if ((put(c, "(") && diff(c, sz * nz->a, k ? 1 : w) && put(c, " + ") &&
                 diff(c, sz * nz->b, k ? w : 1) && put(c, ")")) || UNDO()) {
                return true;
            }
        }
    }
    return UNDO();
#undef UNDO
}

/* oPos.z's factors: 1 / W once, one that varies (Z), constants */
static bool factors(Ctx *c, Ref r, Ref w, bool *rcp, Ref *z, Ref *k, unsigned *nk, int *sign, int depth)
{
    const Node *n = at(c, r);
    *sign *= r < 0 ? -1 : 1;
    if (n->op == N_RCP && !*rcp && equal(c, n->a, w)) {
        *rcp = true;
        return true;
    }
    if (is_const(c, r)) {
        if (*nk == 2) {
            return false;
        }
        k[(*nk)++] = abs(r);
        return true;
    }
    if (n->op == N_MUL && depth > 0) {
        /* only what holds 1 / W, or a constant times Z, is taken apart: Z's
         * own product is not */
        const Node *x = at(c, n->a), *y = at(c, n->b);
        if (x->op == N_RCP || y->op == N_RCP || x->op == N_MUL || y->op == N_MUL || is_const(c, n->a) ||
            is_const(c, n->b)) {
            return factors(c, n->a, w, rcp, z, k, nk, sign, depth - 1) &&
                   factors(c, n->b, w, rcp, z, k, nk, sign, depth - 1);
        }
    }
    if (*z) {
        return false;
    }
    *z = abs(r);
    return true;
}

/* ---- the rows ---- */

/* A sum's terms: a constant (minus one in the sign) times a number */
typedef struct Term { Ref k, f; } Term;
#define TERMS 8

static bool terms(const Ctx *c, Ref r, int sign, Term *t, unsigned *n, int depth)
{
    const Node *x = at(c, r);
    sign *= r < 0 ? -1 : 1;
    if (x->op == N_ZERO) {
        return true;
    }
    if (x->op == N_ADD && depth > 0) {
        return terms(c, x->a, sign, t, n, depth - 1) && terms(c, x->b, sign, t, n, depth - 1);
    }
    if (*n == TERMS) {
        return false;
    }
    Term v = { sign * 2, abs(r) };
    if (is_const(c, r)) {
        v = (Term){ sign * abs(r), 2 };
    } else if (x->op == N_MUL) {
        const bool ka = is_const(c, x->a), kb = is_const(c, x->b);
        if (ka == kb) {
            return false;
        }
        const Ref k = ka ? x->a : x->b, f = ka ? x->b : x->a;
        v = (Term){ sign * (k < 0 ? -1 : 1) * (f < 0 ? -1 : 1) * abs(k), abs(f) };
    }
    t[(*n)++] = v;
    return true;
}

static bool ref(const Ctx *c, Ref r, HleVshZRef *o)
{
    const Node *n = at(c, r);
    *o = (HleVshZRef){ n->op == N_ZERO ? 0 : r < 0 ? -1 : 1, n->op == N_CONST ? n->reg : 255, n->comp };
    return n->op == N_ZERO || n->op == N_ONE || (n->op == N_CONST && !n->rel);
}

/* The number a position's w is: 1.0 (the shader looks whether it is) */
static bool one(const Ctx *c, Ref f)
{
    const Node *n = at(c, f);
    return n->op == N_ONE || (n->op != N_ZERO && n->op != N_CONST && !n->part && n->comp == 3);
}

/* The rows (HleVshZRows) and the terms' size: sign * zz over w is the depth */
static void rows(Ctx *c, Ref zz, Ref w)
{
    HleVshZ *z = c->z;
    HleVshZRows *o = &z->rows;
    Term tz[TERMS], tw[TERMS];
    unsigned nz = 0, nw = 0;
    size_t len = 0;
    if (!terms(c, zz, 1, tz, &nz, 6)) {
        return;
    }
    bool whole = false;
    for (unsigned i = 0; i < nz; i++) {
        whole |= same(c, tz[i].f, w, 8);
    }
    if (whole) {                            /* W is one of the numbers Z is made of */
        tw[nw++] = (Term){ w < 0 ? -2 : 2, abs(w) };
    } else if (!terms(c, w, 1, tw, &nw, 6)) {
        return;
    }
    bool ok = nw > 0;
    for (unsigned i = 0; i < nw && ok; i++) {
        char f[48], k[48];
        ok = name(c, tw[i].f, f, sizeof(f)) && name(c, abs(tw[i].k), k, sizeof(k));
        const int m = ok ? snprintf(z->mag + len, sizeof(z->mag) - len, "%sabs(%s * %s)", i ? " + " : "", f, k) : -1;
        ok = m > 0 && len + (size_t)m < sizeof(z->mag);
        len += ok ? (size_t)m : 0;
    }
    if (!ok) {
        z->mag[0] = 0;
    }
    bool used[TERMS] = { false };
    unsigned n = 0;
    for (unsigned i = 0; i < nw + nz; i++) {
        const Ref f = i < nw ? tw[i].f : tz[i - nw].f;
        Ref kz = 1;
        if (i < nw) {
            for (unsigned j = 0; j < nz; j++) {
                if (!used[j] && same(c, tz[j].f, f, 8)) {
                    used[j] = true;
                    kz = tz[j].k;
                    break;
                }
            }
        } else if (used[i - nw]) {
            continue;
        } else {
            kz = tz[i - nw].k;
        }
        if (n == HLE_VSHZ_ROWS || !ref(c, kz, &o->row[n].z) || !ref(c, i < nw ? tw[i].k : 1, &o->row[n].w)) {
            return;
        }
        o->row[n].one = !(whole && i < nw) && one(c, f);
        n++;
    }
    o->n = (uint8_t)n;
}

static bool finish(Ctx *c)
{
    HleVshZ *z = c->z;
    Ref p = c->r[12][2], w = c->r[12][3], off = 1, zz = 0, k[2];
    unsigned nk = 0;
    int sign = 1;
    bool rcp = false;
    char a[48], b[48] = "";
    if (is_const(c, p) || is_const(c, w)) {
        return false;
    }
    const Node *n = at(c, p);
    if (n->op == N_ADD) {                   /* the viewport's offset */
        const bool kb = is_const(c, n->b);
        if (!kb && !is_const(c, n->a)) {
            return false;
        }
        const int s = p < 0 ? -1 : 1;
        off = s * (kb ? n->b : n->a);
        p = s * (kb ? n->a : n->b);
    }
    if (!factors(c, p, w, &rcp, &zz, k, &nk, &sign, 4) || !rcp || !zz) {
        return false;
    }
    if (!name(c, off, a, sizeof(a))) {
        return false;
    }
    snprintf(z->offset, sizeof(z->offset), "%s%.30s", off < 0 ? "-" : "", a);
    snprintf(a, sizeof(a), "1.0");
    if ((nk > 0 && !name(c, k[0], a, sizeof(a))) || (nk > 1 && !name(c, k[1], b, sizeof(b)))) {
        return false;
    }
    snprintf(z->scale, sizeof(z->scale), "%s%s%s", a, nk > 1 ? " * " : "", b);
    if (!diff(c, sign * zz, w) || !c->len) {
        return false;
    }
    if (ref(c, off, &z->rows.offset) && ref(c, nk > 0 ? k[0] : 2, &z->rows.scale[0]) &&
        ref(c, nk > 1 ? k[1] : 2, &z->rows.scale[1])) {
        rows(c, sign * zz, w);
    }
    z->rows.some = !z->rows.n;
    return true;
}

bool hle_vsh_z(const uint32_t *tokens, unsigned nslots, HleVshZ *z)
{
    Ctx c = { .max = 6000, .z = z, .budget = 4000 };
    memset(z, 0, sizeof(*z));
    c.n = malloc((size_t)c.max * sizeof(Node));
    if (!c.n) {
        return false;
    }
    add_node(&c, (Node){ .op = N_ZERO });   /* 1 */
    add_node(&c, (Node){ .op = N_ONE });    /* 2 */
    for (unsigned i = 0; i < 12; i++) {
        for (unsigned j = 0; j < 4; j++) {
            c.r[i][j] = 1;
        }
    }
    c.r[12][0] = c.r[12][1] = c.r[12][2] = 1;
    c.r[12][3] = 2;
    bool ok = true, final = false;
    for (unsigned s = 0; ok && !final && s < nslots && s < HLE_VSH_MAX_SLOTS; s++) {
        Nv2aVshStep st;
        memset(&st, 0, sizeof(st));
        if (nv2a_vsh_parse_step(&st, tokens + 4 * s) != NV2AVPR_SUCCESS) {
            ok = false;
            break;
        }
        final = st.is_final;
        /* both read before either writes */
        Ref v[2][4] = { { 0 } };
        const Nv2aVshOperation *op[2] = { &st.mac, &st.ilu };
        bool arl = false;
        for (unsigned u = 0; u < 2; u++) {
            if (op[u]->opcode == NV2AOP_NOP) {
                continue;
            }
            for (unsigned o = 0; o < 2; o++) {
                const Nv2aVshOutput *out = &op[u]->outputs[o];
                const bool reg = out->type == NV2ART_TEMPORARY ||
                                 (out->type == NV2ART_OUTPUT && (out->index & 15) == 0);
                arl |= out->type == NV2ART_ADDRESS;
                for (unsigned k = 0; reg && k < 4; k++) {
                    if (((unsigned)out->writemask & (8u >> k)) && !v[u][k]) {
                        v[u][k] = eval(&c, op[u], s, u, k);
                    }
                }
            }
        }
        for (unsigned u = 0; u < 2; u++) {
            for (unsigned o = 0; op[u]->opcode != NV2AOP_NOP && o < 2; o++) {
                const Nv2aVshOutput *out = &op[u]->outputs[o];
                const unsigned r = out->type == NV2ART_TEMPORARY ? (out->index == 12 ? 12 : out->index % 12) :
                                   out->type == NV2ART_OUTPUT && (out->index & 15) == 0 ? 12 : 13;
                for (unsigned k = 0; r < 13 && k < 4; k++) {
                    if ((unsigned)out->writemask & (8u >> k)) {
                        c.r[r][k] = v[u][k];
                    }
                }
            }
        }
        if (arl) {
            c.a0_slot[++c.a0] = (uint8_t)s;
        }
    }
    ok = ok && final && !c.full && finish(&c) && !c.full;
    free(c.n);
    return ok;
}
