#!/usr/bin/env python3
"""nxdk's mesh sample turned into a heavy scene: many small objects a frame, each with its own matrix
and states, as a game's draws come. xbox_scene.py <nxdk/samples/mesh> <out folder>"""
import shutil, sys

src, out = sys.argv[1:]
shutil.copytree(src, out)
p = out + "/main.c"
s = open(p).read()


def swap(a, b):
    global s
    assert s.count(a) == 1, (a, s.count(a))
    s = s.replace(a, b)


swap("    if ((status = pb_init())) {", "    pb_size(4 << 20);\n    if ((status = pb_init())) {")
swap("        /* Begin drawing triangles */\n        draw_indices();\n", """        for (int k = 0; k < 1000; k++) {
            /* the object's place and states: a matrix, blending, culling, a filter */
            VECTOR scale = {0.12f, 0.12f, 0.12f, 1}, at = {(k % 40) * 5.0f - 98.0f, (k / 40) * 6.0f - 72.0f, 0, 1};
            matrix_unit(m_model);
            matrix_rotate(m_model, m_model, v_obj_rot);
            matrix_scale(m_model, m_model, scale);
            matrix_translate(m_model, m_model, at);
            p = pb_begin();
            p = pb_push1(p, NV20_TCL_PRIMITIVE_3D_VP_UPLOAD_CONST_ID, 96);
            pb_push(p++, NV20_TCL_PRIMITIVE_3D_VP_UPLOAD_CONST_X, 16);
            memcpy(p, m_model, 16 * 4); p += 16;
            p = pb_push1(p, NV097_SET_BLEND_ENABLE, k & 1);
            p = pb_push1(p, NV097_SET_CULL_FACE_ENABLE, (k >> 1) & 1);
            p = pb_push1(p, NV20_TCL_PRIMITIVE_3D_TX_FILTER(0), k & 4 ? 0x04074000 : 0x02022000);
            pb_end(p);
            set_attrib_pointer(0, NV097_SET_VERTEX_DATA_ARRAY_FORMAT_TYPE_F, 3, sizeof(Vertex), &alloc_vertices[0]);
            set_attrib_pointer(9, NV097_SET_VERTEX_DATA_ARRAY_FORMAT_TYPE_F, 2, sizeof(Vertex), &alloc_vertices[6]);
            const unsigned first = (k * 24) % (num_indices - 24);
            p = pb_begin();
            p = pb_push1(p, NV097_SET_BEGIN_END, TRIANGLES);
            pb_push(p++, 0x40000000 | NV20_TCL_PRIMITIVE_3D_INDEX_DATA, 24);
            memcpy(p, &indices[first], 24 * 4);
            p += 24;
            p = pb_push1(p, NV097_SET_BEGIN_END, NV097_SET_BEGIN_END_OP_END);
            pb_end(p);
        }
""")
swap('pb_print("Mesh Demo\\n");', 'pb_print("Scene\\n");')
open(p, "w").write(s)
