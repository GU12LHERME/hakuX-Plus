#!/usr/bin/env python3
"""nxdk's triangle sample turned into two walls far away, a blue one a few steps of the depth buffer in front
of a red one, each of its own quads, the camera going round them: as a game's windows in front of a building's
bricks. No red may show. xbox_walls.py <nxdk/samples/triangle> <out folder> <steps>"""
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
s = s[:start] + """#define QUADS (7 * 5 + 9 * 6)
static ColoredVertex verts[QUADS * 6];
static const float CENTRE[3] = { 634.6f, 83.4f, -1046.2f };

static ColoredVertex *wall(ColoredVertex *v, int nx, int ny, float nearer, float red, float blue)
{
    static const int at[6][2] = { {0, 0}, {0, 1}, {1, 1}, {0, 0}, {1, 1}, {1, 0} };
    for (int q = 0; q < nx * ny; q++) {
        for (int k = 0; k < 6; k++, v++) {
            v->pos[0] = CENTRE[0] + 1000.0f * (q % nx + at[k][0]) / nx - 500.0f;
            v->pos[1] = CENTRE[1] + 800.0f * (q / nx + at[k][1]) / ny - 400.0f;
            v->pos[2] = CENTRE[2] - nearer;
            v->color[0] = red;
            v->color[1] = 0;
            v->color[2] = blue;
        }
    }
    return v;
}

/* World to screen: the camera 800 from the walls, turned by yaw; near 1, far 4000 */
static void camera(float m[4][4], float yaw)
{
    const float c = cosf(yaw), n = sinf(yaw), q = 4000.0f / 3999.0f;
    const float eye[4][3] = { { c, 0, -n }, { 0, 1, 0 }, { n, 0, c },
        { -(CENTRE[0] * c + CENTRE[2] * n), -CENTRE[1], CENTRE[0] * n - CENTRE[2] * c + 800.0f } };
    for (int i = 0; i < 4; i++) {
        const float w = eye[i][2];
        m[i][0] = 320.0f * w + 384.0f * eye[i][0];
        m[i][1] = 240.0f * w - 384.0f * eye[i][1];
        m[i][2] = 16777215.0f * (q * w - (i == 3 ? q : 0));
        m[i][3] = w;
    }
}
""" + s[end:]
swap("    init_shader();\n    alloc_vertices", """    init_shader();
    wall(wall(verts, 9, 6, STEPSf * 800 * 800 / 16777215, 0, 1), 7, 5, 0, 1, 0);
    alloc_vertices""".replace("STEPS", str(float(steps))))
swap("        /* Send shader constants\n", """        camera(m_viewport, 0.6f * sinf(frames_total * 0.013f));

        /* Send shader constants
""")
swap("        draw_arrays(NV097_SET_BEGIN_END_OP_TRIANGLES, 0, num_vertices);\n",
     "        for (i = 0; i < num_vertices; i += 240) {\n"
     "            draw_arrays(NV097_SET_BEGIN_END_OP_TRIANGLES, i, num_vertices - i < 240 ? num_vertices - i : 240);\n"
     "        }\n")
swap("""        /* Set shader constants cursor at C0 */
""", """        p = pb_push1(p, NV097_SET_CONTROL0, 0x00100001);    /* z, as games: pbkit turns the W buffer on */
        p = pb_push1(p, NV097_SET_DEPTH_TEST_ENABLE, 1);
        p = pb_push1(p, NV097_SET_CULL_FACE_ENABLE, 0);

        /* Set shader constants cursor at C0 */
""")
start = s.index('        pb_print("Triangle Demo\\n");')
end = s.index("        pb_draw_text_screen();\n", start) + len("        pb_draw_text_screen();\n")
s = s[:start] + s[end:]
open(p, "w").write(s)
m = open(out + "/Makefile").read()
open(out + "/Makefile", "w").write(m.replace("triangle", "walls " + steps))
