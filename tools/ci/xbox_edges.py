#!/usr/bin/env python3
"""nxdk's triangle sample turned into a picture for the edges' test: the frame cleared to one colour, then
a full-target quad over it, as titles draw them. xbox_edges.py <nxdk/samples/triangle> <out folder> <kind>

  full   the whole 640x480, its corners a hair off D3D's 0.53125 (a program's own divide by w does that):
         no pixel of the clear colour may be left
  short  from row 1 and to column 638, as The Simpsons: Hit & Run's menus: the television hid the rest"""
import shutil, sys

src, out, kind = sys.argv[1:]
shutil.copytree(src, out)
p = out + "/main.c"
s = open(p).read()


def swap(a, b):
    global s
    assert s.count(a) == 1, (a, s.count(a))
    s = s.replace(a, b)


start = s.index("static const ColoredVertex verts[] = {")
end = s.index("};", start) + 2
x0, y0, x1, y1 = {"full": (0, 0, 640, 480), "short": (0, 1, 638, 479)}[kind]
at = lambda x, y: "{{%.7ff, %.7ff, 1.0f}, {0.1f, 0.1f, 0.3f}}" % (x / 320 - 1, 1 - y / 240)
quad = [(x0, y1), (x0, y0), (x1, y0), (x0, y1), (x1, y0), (x1, y1)]
s = s[:start] + "static const ColoredVertex verts[] = {" + ", ".join(at(*v) for v in quad) + "};" + s[end:]
swap("matrix_viewport(m_viewport, 0, 0,", "matrix_viewport(m_viewport, 0.53135f, 0.53135f,")
swap("pb_fill(0, 0, width, height, 0x00000000);", "pb_fill(0, 0, width, height, 0xFF9BFBFC);")
start = s.index('        pb_print("Triangle Demo\\n");')
end = s.index("        pb_draw_text_screen();\n", start) + len("        pb_draw_text_screen();\n")
s = s[:start] + s[end:]
open(p, "w").write(s)
m = open(out + "/Makefile").read()
open(out + "/Makefile", "w").write(m.replace("triangle", kind))
