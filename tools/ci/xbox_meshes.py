#!/usr/bin/env python3
"""nxdk's triangle sample turned into a billboard in a city: a blue sheet in front of a red one by a few steps of
the depth buffer, 50 m away and two thousand from the world's origin, two meshes, each with its own place and
so its own matrix, multiplied in floats as a game does (near plane 0.1, far 10000), the camera moving. No red
may show. xbox_meshes.py <nxdk/samples/triangle> <out folder> <steps>"""
import shutil, sys

src, out, steps = sys.argv[1:]
shutil.copytree(src, out)
p = out + "/main.c"
s = open(p).read()


def swap(a, b):
    global s
    assert s.count(a) == 1, (a, s.count(a))
    s = s.replace(a, b)


start = s.index("static const ColoredVertex verts[] = {")
end = s.index("};", start) + 2
s = s[:start] + """#define NEAR 0.1f
#define FAR 10000.0f
#define DIST 50.0f
#define SCREEN_Z 16777215.0f
static ColoredVertex verts[(7 * 5 + 9 * 6) * 6];
/* the sheets' middle, in the world, and each mesh's own origin */
static const float MIDDLE[3] = { 1874.25f, 41.5f, -2210.75f };
static const float ORIGIN[2][3] = { { 1891.0f, 12.0f, -2231.0f }, { 1846.0f, 53.0f, -2198.0f } };

static ColoredVertex *sheet(ColoredVertex *v, int mesh, int nx, int ny, float nearer)
{
    static const int at[6][2] = { {0, 0}, {0, 1}, {1, 1}, {0, 0}, {1, 1}, {1, 0} };
    for (int q = 0; q < nx * ny; q++) {
        for (int k = 0; k < 6; k++, v++) {
            v->pos[0] = MIDDLE[0] - ORIGIN[mesh][0] + 60.0f * (q % nx + at[k][0]) / nx - 30.0f;
            v->pos[1] = MIDDLE[1] - ORIGIN[mesh][1] + 48.0f * (q / nx + at[k][1]) / ny - 24.0f;
            v->pos[2] = MIDDLE[2] - ORIGIN[mesh][2] - nearer;
            v->color[0] = mesh;
            v->color[1] = 0;
            v->color[2] = !mesh;
        }
    }
    return v;
}

/* Each step rounded to a float, as SSE does */
static void product(float r[4][4], float a[4][4], float b[4][4])
{
    for (int i = 0; i < 4; i++) {
        for (int j = 0; j < 4; j++) {
            volatile float sum = a[i][0] * b[0][j];
            for (int k = 1; k < 4; k++) {
                volatile float x = a[i][k] * b[k][j];
                sum = sum + x;
            }
            r[i][j] = sum;
        }
    }
}

/* World to screen: the camera around the sheets, 50 m away, turning */
static void camera(float m[4][4], float t)
{
    const float yaw = 0.6f * sinf(t), c = cosf(yaw), n = sinf(yaw), q = FAR / (FAR - NEAR);
    const float eye[3] = { MIDDLE[0] - DIST * n + 3.0f * sinf(t * 1.7f), MIDDLE[1] + 4.0f * sinf(t * 0.7f),
                           MIDDLE[2] - DIST * c };
    float view[4][4] = { { c, 0, n, 0 }, { 0, 1, 0, 0 }, { -n, 0, c, 0 }, { 0, 0, 0, 1 } };
    for (int j = 0; j < 3; j++) {
        volatile float sum = eye[0] * view[0][j];
        for (int k = 1; k < 3; k++) {
            volatile float x = eye[k] * view[k][j];
            sum = sum + x;
        }
        view[3][j] = -sum;
    }
    float proj[4][4] = { { 1.2f, 0, 0, 0 }, { 0, 1.6f, 0, 0 }, { 0, 0, q, 1 }, { 0, 0, -NEAR * q, 0 } };
    float port[4][4] = { { 320, 0, 0, 0 }, { 0, -240, 0, 0 }, { 0, 0, SCREEN_Z, 0 }, { 320, 240, 0, 1 } };
    float vp[4][4];
    product(vp, view, proj);
    product(m, vp, port);
}
""" + s[end:]
swap("    init_shader();\n    alloc_vertices", """    init_shader();
    sheet(sheet(verts, 0, 9, 6, STEPSf * DIST * DIST / NEAR / SCREEN_Z), 1, 7, 5, 0);
    alloc_vertices""".replace("STEPS", str(float(steps))))
swap("        /* Send shader constants\n", """        camera(m_viewport, frames_total * 0.013f);

        /* Send shader constants
""")
start = s.index("        /* Set shader constants cursor at C0 */\n")
end = s.index("        pb_end(p);\n", start)
s = s[:start] + """        p = pb_push1(p, NV097_SET_CONTROL0, 0x00100001);    /* z, as games: pbkit turns the W buffer on */
        p = pb_push1(p, NV097_SET_DEPTH_TEST_ENABLE, 1);
        p = pb_push1(p, NV097_SET_CULL_FACE_ENABLE, 0);
""" + s[end:]
swap("        draw_arrays(NV097_SET_BEGIN_END_OP_TRIANGLES, 0, num_vertices);\n",
     """        for (int mesh = 0; mesh < 2; mesh++) {
            const float *o = ORIGIN[mesh];
            float world[4][4] = { { 1, 0, 0, 0 }, { 0, 1, 0, 0 }, { 0, 0, 1, 0 }, { o[0], o[1], o[2], 1 } }, all[4][4];
            product(all, world, m_viewport);
            p = pb_begin();
            p = pb_push1(p, NV097_SET_TRANSFORM_CONSTANT_LOAD, 96);
            pb_push(p++, NV097_SET_TRANSFORM_CONSTANT, 16);
            memcpy(p, all, 16 * 4);
            p += 16;
            pb_end(p);
            const int first = mesh ? 9 * 6 * 6 : 0, count = mesh ? 7 * 5 * 6 : 9 * 6 * 6;
            for (i = 0; i < count; i += 240) {
                draw_arrays(NV097_SET_BEGIN_END_OP_TRIANGLES, first + i, count - i < 240 ? count - i : 240);
            }
        }
""")
start = s.index('        pb_print("Triangle Demo\\n");')
end = s.index("        pb_draw_text_screen();\n", start) + len("        pb_draw_text_screen();\n")
s = s[:start] + s[end:]
open(p, "w").write(s)
m = open(out + "/Makefile").read()
open(out + "/Makefile", "w").write(m.replace("triangle", "meshes " + steps))
