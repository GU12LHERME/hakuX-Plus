#!/usr/bin/env python3
"""gpu_run.py's pictures against the console's: gpu_compare.py <ours> <golden results> <out> [<an earlier table.json>]

A pixel is wrong when a channel is more than 24 off the console's and no neighbour of the console's pixel is nearer
(a line one pixel over is not an error worth finding first). The table, the worst first, and a sheet of the worst
ones (the console's, ours, where they differ) in the log as base64 JPEGs, since the log is what can be read."""
import base64, io, json, os, sys
import numpy as np
from PIL import Image, ImageDraw

ours, golden, out = sys.argv[1:4]
before = json.load(open(sys.argv[4])) if len(sys.argv) > 4 and os.path.exists(sys.argv[4]) else {}
os.makedirs(out, exist_ok=True)
LIMIT, SHOW = 24, int(os.environ.get("SHOW", "2"))


def load(p):
    return np.asarray(Image.open(p).convert("RGB")).astype(np.int16)


def wrong(a, b):
    """Per pixel: ours (a) far from the console's (b) and from its neighbours."""
    if a.shape != b.shape:
        return None
    bad = np.abs(a - b).max(axis=2) > LIMIT
    strict = bad.copy()
    for dy in (-1, 0, 1):
        for dx in (-1, 0, 1):
            if (dx or dy) and bad.any():
                bad &= np.abs(a - np.roll(b, (dy, dx), (0, 1))).max(axis=2) > LIMIT
    return strict, bad


table, missing = {}, []
for root, _, files in sorted(os.walk(golden)):
    suite = os.path.basename(root)
    if not os.path.isdir(os.path.join(ours, suite)):
        if files:
            missing.append(suite)
        continue
    for f in sorted(files):
        p = os.path.join(ours, suite, f)
        # the depth buffers' own pictures: memory the core never writes
        if not f.endswith(".png") or f.endswith("_ZB.png") or not os.path.exists(p):
            continue
        try:
            r = wrong(load(p), load(os.path.join(root, f)))
        except Exception as e:
            print("can't read", suite, f, e)
            continue
        table[f"{suite}/{f[:-4]}"] = [100.0, 100.0] if r is None else [round(100 * float(x.mean()), 3) for x in r]
json.dump(table, open(os.path.join(out, "table.json"), "w"), indent=0)

FAIL = 0.25     # per cent of the picture
suites = {}
for k, (s, t) in table.items():
    suites.setdefault(k.split("/")[0], []).append((t, k))
print(f"{len(table)} pictures compared; as the console's: {sum(t <= FAIL for _, t in table.values())}; "
      f"the average picture is {np.mean([t for _, t in table.values()]) if table else 0:.3f} % wrong")
print("suites with nothing of ours:", missing)
print(f"{'suite':40s} {'same':>9s}  worst")
for s, l in sorted(suites.items(), key=lambda x: -sum(t > FAIL for t, _ in x[1]) / len(x[1])):
    bad = sorted((x for x in l if x[0] > FAIL), reverse=True)
    if bad:
        print(f"{s:40s} {len(l) - len(bad):4d}/{len(l):<4d}  " + ", ".join(f"{k.split('/')[1]} {t:g}" for t, k in bad[:6]))
for s, l in sorted(suites.items()):         # every picture that isn't the console's, to look up
    bad = sorted((x for x in l if x[0] > FAIL), reverse=True)
    if bad:
        print(f"ALL {s}: " + " ".join(f"{k.split('/')[1]}={t:g}" for t, k in bad))
if before:
    better = {k: (before[k][1], v[1]) for k, v in table.items() if k in before and v[1] < before[k][1] - 0.1}
    worse = {k: (before[k][1], v[1]) for k, v in table.items() if k in before and v[1] > before[k][1] + 0.1}
    print(f"against the run before: {len(better)} better, {len(worse)} worse")
    for name, d in (("worse", worse), ("better", better)):
        for k, (a, b) in sorted(d.items(), key=lambda x: -abs(x[1][0] - x[1][1]))[:80]:
            print(f"  {name}: {k} {a:g} -> {b:g}")

# the sheets
pick = os.environ.get("PICK", "").split()
rows, W, H = [], *((320, 240) if pick else (212, 159))
for s, l in sorted(suites.items()):
    bad = sorted((x for x in l if x[0] > FAIL), reverse=True)
    # the worst, then ones as far from it as there are
    chosen = [bad[i * len(bad) // SHOW] for i in range(min(SHOW, len(bad)))] if bad else []
    if pick:
        chosen = [(t, k) for t, k in l if any(k.startswith(p) for p in pick)]
    rows += [(k, t) for t, k in chosen]
for n in range(0, len(rows), 24):
    part = rows[n:n + 24]
    im = Image.new("RGB", (W * 3 * 2 + 8, (H + 12) * ((len(part) + 1) // 2)), (40, 40, 40))
    d = ImageDraw.Draw(im)
    for i, (k, t) in enumerate(part):
        x0, y0 = (i % 2) * (W * 3 + 8), (i // 2) * (H + 12)
        a, b = Image.open(f"{ours}/{k}.png").convert("RGB"), Image.open(f"{golden}/{k}.png").convert("RGB")
        r = wrong(np.asarray(a).astype(np.int16), np.asarray(b).astype(np.int16))
        m = Image.fromarray((r[1] * 255).astype(np.uint8)).convert("RGB") if r else b
        for j, q in enumerate((b, a, m)):
            im.paste(q.resize((W, H), Image.BILINEAR), (x0 + j * W, y0 + 12))
        d.text((x0 + 2, y0), f"{k} {t:g}%"[:100], fill=(255, 255, 0))
    buf = io.BytesIO()
    im.save(buf, "JPEG", quality=60)
    data = base64.b64encode(buf.getvalue()).decode()
    print(f"SHEET {n // 24} BEGIN {len(data)}")
    for i in range(0, len(data), 4000):
        print("S|" + data[i:i + 4000])
    print(f"SHEET {n // 24} END")

# PIX="name:x0,y0,x1,y1,sx,sy ...": the pixels themselves, ours and the console's
for w in os.environ.get("PIX", "").split():
    k, r = w.rsplit(":", 1)
    x0, y0, x1, y1, sx, sy = map(int, r.split(","))
    for who, d in (("console", golden), ("ours", ours)):
        if os.path.exists(f"{d}/{k}.png"):
            q = np.asarray(Image.open(f"{d}/{k}.png").convert("RGBA"))
            print(f"PIX {k} {who}")
            for y in range(y0, y1, sy):
                print(f"{y:4d}", " ".join("%02x%02x%02x%02x" % tuple(q[y, x][[3, 0, 1, 2]]) for x in range(x0, x1, sx)))
