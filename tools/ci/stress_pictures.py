#!/usr/bin/env python3
"""A few suites of the GPU test over and over with several APKs by turns, on one machine: which pictures come out
other than they mostly do, and with which APK. stress_pictures.py <minutes> <scale> <suite,suite> <name=apk>..."""
import collections, glob, os, re, shutil, subprocess, sys, time
import numpy as np
from PIL import Image

minutes, scale, only, apks = float(sys.argv[1]), sys.argv[2], sys.argv[3].split('/'), [a.split("=", 1) for a in sys.argv[4:]]
only = only[int(os.environ.get("MACHINE", "0")) % len(only)]      # "a,b/c": some machines a and b, the others c
PKG, ADB = "io.github.gu12lherme.hakuxplus", ["adb", "-s", "localhost:5555"]


def load(p):
    return np.asarray(Image.open(p).convert("RGB")).astype(np.int16)


took, runs = collections.defaultdict(lambda: collections.defaultdict(list)), collections.Counter()
stops, shown, usual = collections.Counter(), collections.Counter(), {}
subprocess.run([*ADB, "shell", "logcat -G 16M"], capture_output=True)
end, k = time.time() + 60 * minutes, 0
while time.time() < end:
    name, apk = apks[k % len(apks)]
    k += 1
    subprocess.run([*ADB, "uninstall", PKG], capture_output=True)
    shutil.rmtree("pics", ignore_errors=True)
    r = subprocess.run([sys.executable, "tools/ci/gpu_run.py", apk, "tests.iso", "sample.json", "golden", "0", "1", "pics"],
                       env={**os.environ, "ONLY": only, "SCALE": scale}, capture_output=True, text=True)
    n = 0
    for p in glob.glob("pics/**/*.png", recursive=True):
        t = "/".join(p.split("/")[-2:])
        g = f"golden/results/{t}"
        if p.endswith("_ZB.png") or not os.path.exists(g):
            continue
        a, b = load(p), load(g)
        n += 1
        took[t][name].append(100.0 if a.shape != b.shape else round(100 * float((np.abs(a - b).max(axis=2) > 24).mean()), 2))
        if a.shape == b.shape:              # what is off, where, the first times (each picture's own usual aside)
            m = np.abs(a - b).max(axis=2) > 24
            v = round(100 * float(m.mean()), 2)
            usual[t] = min(usual.get(t, 100.0), v)
            if v > usual[t] + 0.3 and shown["where", t] < 3 and len(took[t][name]) > 1:
                shown["where", t] += 1
                ys, xs = np.nonzero(m)
                rows, cols = np.bincount(ys, minlength=480), np.bincount(xs, minlength=640)
                got = collections.Counter(map(tuple, a[m][::max(1, len(ys) // 400)].tolist())).most_common(3)
                want = collections.Counter(map(tuple, b[m][::max(1, len(ys) // 400)].tolist())).most_common(3)
                print(f"WHERE {name} {t} {v} x {xs.min()}..{xs.max()} y {ys.min()}..{ys.max()} rows {np.argsort(-rows)[:4].tolist()} "
                      f"{np.sort(-rows)[:4].tolist()} cols {np.argsort(-cols)[:4].tolist()} {np.sort(-cols)[:4].tolist()} got {got} want {want}", flush=True)
    # LOOK="Suite/Test=rect ...": the renderer's lines (gpu_props' debug.hakux.pbdraws) around the draws of a
    # texture or a target of that size in this run, for one run that came out right and three that didn't
    for look in os.environ.get("LOOK", "").split():
        t, mark = look.split("=")
        v = took[t + ".png"][name][-1:] or [100.0]
        kind = (t, "off" if v[0] > 0.4 else "right")
        if shown[kind] >= (3 if v[0] > 0.4 else 1):
            continue
        shown[kind] += 1
        ls = subprocess.run([*ADB, "shell", "logcat -d | grep -E 'hakuX-hle-pb' | grep -vE 'per s|kicks'"], capture_output=True, text=True).stdout.splitlines()
        at = [i for i, l in enumerate(ls) if re.search(mark, l)]
        print(f"LOOK {name} {t} {kind[1]} {v[0]}: {len(ls)} lines, {len(at)} of it")
        near = sorted({j for i in at[:40] for j in range(max(0, i - 3), min(len(ls), i + 9))})
        for n_, j in enumerate(near[:90]):
            if n_ and near[n_ - 1] != j - 1:
                print("   --")
            print("  ", ls[j][40:560], flush=True)
    runs[name] += 1
    print(f"{time.strftime('%T')} {name}: {n} pictures", "" if n else r.stdout[-1500:] + r.stderr[-1500:], flush=True)
    if "stopped at" in r.stdout:
        stops[name] += 1
        if sum(stops.values()) <= 4:
            print(r.stdout[r.stdout.index("stopped at"):][:60000], flush=True)
print("RUNS", dict(runs), "STOPPED", dict(stops))
for t, by in sorted(took.items()):
    best = min(min(v) for v in by.values())
    odd = {name: [x for x in v if x > best + 0.3] for name, v in by.items()}
    if any(odd.values()):
        print(f"ODD {t} best {best}: " + "; ".join(f"{name} {len(o)}/{len(by[name])} {sorted(o)[-1] if o else ''}" for name, o in odd.items()))
for t, by in sorted(took.items()):          # what each APK's pictures mostly are
    mid = {name: sorted(v)[len(v) // 2] for name, v in by.items()}
    if max(mid.values()) > 0.25:
        print(f"MID {t} " + " ".join(f"{name}={m}" for name, m in mid.items()))
