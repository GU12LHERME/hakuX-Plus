#!/usr/bin/env python3
"""The APK's core on an arm64 Android, running Xbox programs: core_run.py hakuX-Plus.apk <folder of .iso>"""
import glob, io, os, re, subprocess, sys, time

PKG = "io.github.gu12lherme.hakuxplus"
ADB = ["adb", "-s", "localhost:5555"]


def adb(*args, check=True, raw=False, timeout=180):
    r = subprocess.run([*ADB, *args], capture_output=True, timeout=timeout)
    if check and r.returncode:
        raise SystemExit(f"adb {args}: {r.stdout!r} {r.stderr!r}")
    return r.stdout if raw else r.stdout.decode(errors="replace")


def sh(cmd, check=False):
    return adb("shell", cmd, check=check)


def picture(cols=96, rows=30):
    """The screen, as characters: what the log can show of it."""
    from PIL import Image
    data = adb("exec-out", "screencap", "-p", raw=True, check=False)
    try:
        im = Image.open(io.BytesIO(data)).convert("RGB")
    except Exception as e:
        print("no picture:", e, data[:80])
        return
    small = im.resize((cols, rows), Image.BOX)
    colors = len(set(im.resize((320, 180)).getdata()))
    print(f"screen {im.size}, {colors} colours")
    for y in range(rows):
        print("  |" + "".join(" .:-=+*#%@"[min(9, sum(small.getpixel((x, y))) * 10 // 766)] for x in range(cols)))


def run(name, iso, seconds=20):
    print(f"\n=== {name}")
    sh(f"am force-stop {PKG}; logcat -c")
    home = f"/data/data/{PKG}/files"
    adb("push", iso, "/data/local/tmp/d.iso")
    print(sh(f"mkdir -p {home} && cp /data/local/tmp/d.iso {home}/{name}.iso && chown $(stat -c %u:%g /data/data/{PKG}) {home} {home}/{name}.iso && restorecon -R {home}"))
    print(sh(f"am start -W -n {PKG}/com.rfandango.haku_x.NativeCoreActivity --es dvdUri 'file://{home}/{name}.iso'"))
    time.sleep(seconds)
    picture()
    print(sh("ps -A -o PID,RSS,PCPU,NAME | grep hakux"))
    print(sh("logcat -d -v brief | grep -E '^[A-Z]/(hakuX|libc |DEBUG|AndroidRuntime)' | grep -vE 'queue family|per s:|ff3d=|kicks 0 |-imports|picks frames|vk: ' | cut -c1-240 | tail -45"))


def nodes():
    import xml.etree.ElementTree as ET
    out = sh("uiautomator dump /sdcard/ui.xml >/dev/null 2>&1; cat /sdcard/ui.xml; rm -f /sdcard/ui.xml")
    try:
        return [n for n in ET.fromstring(out[out.index("<?xml"):]).iter("node")]
    except (ValueError, ET.ParseError):
        return []


def tap(text):
    import re
    for _ in range(8):
        for n in nodes():
            if (n.get("text") or n.get("content-desc")) == text:
                x0, y0, x1, y1 = map(int, re.findall(r"\d+", n.get("bounds")))
                sh(f"input tap {(x0 + x1) // 2} {(y0 + y1) // 2}")
                time.sleep(1)
                return True
        time.sleep(1)
    print("not on the screen:", text, [n.get("text") for n in nodes() if n.get("text")])
    return False


def menu(item):
    """The game's menu (back) and one of its items."""
    sh("input keyevent BACK")
    time.sleep(1)
    print("menu:", [n.get("text") for n in nodes() if n.get("text")])
    return tap(item)


def report(draws=0):
    """The menu's report of a defect: eight pictures and what three frames draw, in the logs."""
    logs = f"/data/data/{PKG}/files/logs/current"
    menu("Report a defect in the picture")
    time.sleep(10)
    print(sh(f"ls -l {logs}; head -8 {logs}/defect-*-draws.txt | cut -c1-420"))
    pictures = int(sh(f"ls {logs} | grep -c 'defect-.*jpg'") or 0)
    lines = int(sh(f"cat {logs}/defect-*-draws.txt | grep -c vsh") or 0)
    print(f"report: {pictures} pictures, {lines} draws")
    if pictures < 8 or lines < draws:
        raise SystemExit("error: the report of a defect isn't in the logs")


def session(name):
    """The program left running by run(): the menu, a picture, Save and exit, and on from there."""
    print(f"\n=== {name}: the menu")
    files = f"/data/data/{PKG}/files"
    menu("Take a screenshot")
    time.sleep(3)
    print(sh("ls -l /sdcard/Pictures/*/ 2>&1"))
    report()
    menu("Save and exit")
    time.sleep(8)
    print(sh(f"ls -lR {files}/native/states; cat {files}/play_log.json"))
    state = sh(f"ls {files}/native/states/*/slot0.hxs").strip()
    if not state.endswith(".hxs"):
        print("error: no state saved")
        return
    sh(f"am force-stop {PKG}; logcat -c")
    print(sh(f"am start -W -n {PKG}/com.rfandango.haku_x.NativeCoreActivity --es dvdUri 'file://{files}/{name}.iso' --es loadstate '{state}'"))
    time.sleep(12)
    picture()
    print(sh("logcat -d -v brief | grep -E 'state|stop:|Fatal' | cut -c1-240 | head -30"))


def text_pixels():
    """Bright pixels in the screen's upper left quarter: nxdk's debugPrint text."""
    from PIL import Image
    im = Image.open(io.BytesIO(adb("exec-out", "screencap", "-p", raw=True))).convert("L").crop((160, 60, 640, 360))
    return sum(1 for p in im.getdata() if p > 160)


def modded(name, iso):
    """A mod of the user's on the program: its text's first letter becomes its end."""
    import json, struct, tempfile
    d = open(iso, "rb").read()
    at = d.index(b"XBEH")
    base, count, table = struct.unpack_from("<I", d, at + 0x104)[0], *struct.unpack_from("<II", d, at + 0x11C)
    where = d.index(b"Hello nxdk!") - at
    va = None
    for i in range(count):
        s = at + table - base + i * 0x38
        _, v, _, raw, size = struct.unpack_from("<5I", d, s)
        if raw <= where < raw + size:
            va = v + where - raw
    before = text_pixels()
    files = f"/data/data/{PKG}/files"
    tmp = tempfile.mkdtemp()
    open(tmp + "/mod.txt", "w").write(f"name: Test\naspect: 16:9\n\n[default.xbe]\n0x{va:08X}: 48 65 -> 00 00\n")
    json.dump({"FFFF0002.0/mod/user-test": True}, open(tmp + "/mod_choices.json", "w"))
    sh(f"am force-stop {PKG}; mkdir -p {files}/user_mods/FFFF0002.0/user-test")
    adb("push", tmp + "/mod.txt", f"{files}/user_mods/FFFF0002.0/user-test/mod.txt")
    adb("push", tmp + "/mod_choices.json", f"{files}/mod_choices.json")
    sh(f"chown -R $(stat -c %u:%g /data/data/{PKG}) {files}/user_mods {files}/mod_choices.json; restorecon -R {files}")
    run(name, iso)
    print(sh("logcat -d -v brief | grep -iE 'mods|aspect' | cut -c1-240 | head"))
    after = text_pixels()
    print(f"text pixels: {before} before the mod, {after} with it")
    if not after < before / 2:
        raise SystemExit("error: the mod's patch didn't show")
    sh(f"rm -rf {files}/user_mods {files}/mod_choices.json")


def profile(name, seconds):
    """Where the program's threads spend their time (simpleperf, by the CPU clock)."""
    symbols = os.path.abspath(sys.argv[3]) if len(sys.argv) > 3 else None
    sh("setprop security.perf_harden 0; echo -1 > /proc/sys/kernel/perf_event_paranoid")
    if symbols:
        # the core with its symbols under the path the running one has
        adb("push", symbols, "/data/local/tmp/", check=False)
        sh(f"cd /data/local/tmp; for l in $(grep -o '/data/app/.*/libhakuxcore[0-9]*.so' /proc/$(pidof {PKG}:native)/maps | sort -u); do "
           "mkdir -p fs$(dirname $l); cp $(find symbols -name $(basename $l) | head -1) fs$l; done")
    print(sh(f"cd /data/local/tmp; simpleperf record -p $(pidof {PKG}:native) -e cpu-clock -f 2000 --duration {seconds} -o p.data 2>&1 | tail -1"))
    print(f"--- {name}: threads")
    print(sh("cd /data/local/tmp; simpleperf report -i p.data --sort tid,comm --percent-limit 0.5 2>/dev/null | tail -n +7 | head -20"))
    by_thread(name)
    print(f"--- {name}: the core's code")
    print(sh("cd /data/local/tmp; simpleperf report -i p.data --symfs fs --sort tid,comm,dso,symbol --percent-limit 0.05 2>&1 | grep -vE 'pastel|Thread<' | sed -E 's#/data/app/[^ ]*/lib/arm64/##' | tr -s ' ' | cut -c1-150 | head -90"))


def by_thread(name, tops=4):
    """The busiest threads' code, one by one (SwiftShader's left out); addresses without a symbol by the mapping
    they are in (the vDSO, code translated for the guest or for the sound's DSPs)."""
    import re
    maps = []
    for l in sh(f"cat /proc/$(pidof {PKG}:native)/maps").splitlines():
        w = l.split(None, 5)
        a, b = (int(x, 16) for x in w[0].split("-"))
        if "x" in w[1]:
            maps.append((a, b, w[5] if len(w) > 5 else "anonymous"))
    out = sh("cd /data/local/tmp; simpleperf report -i p.data --symfs fs --sort tid,comm --percent-limit 0.8 2>/dev/null | tail -n +7")
    tids = [w[1:3] for w in (l.split() for l in out.splitlines()) if len(w) >= 3 and w[1].isdigit() and "Thread<" not in l][:tops]
    for tid, comm in tids:
        rows, where, rest = [], {}, {}
        for l in sh(f"cd /data/local/tmp; simpleperf report -i p.data --symfs fs --tids {tid} --sort dso,symbol 2>/dev/null").splitlines():
            m = re.match(r"([0-9.]+)% +(\S+(?: \S+)*?) {2,}(.*)", l)
            if not m:
                continue
            p, dso, sym = float(m[1]), m[2], m[3].strip()
            u = re.match(r"unknown\[\+([0-9a-f]+)\]", sym)
            if u and "unknown" in dso:
                at = int(u[1], 16) & 0xFFFFFFFFFFFF
                k = next((n for a, b, n in maps for x in (at, at | 0x7F0000000000) if a <= x < b), "unmapped")
                where[k] = where.get(k, 0) + p
                rest[at & ~0x3F] = rest.get(at & ~0x3F, 0) + p
            else:
                dso = dso.rsplit("/", 1)[-1]
                rows.append((p, dso, sym))
        print(f"--- {name}: thread {tid} {comm}: no symbol by mapping: {({k: round(v, 1) for k, v in where.items()})}")
        for p, dso, sym in sorted(rows, reverse=True)[:22]:
            print(f"  {p:6.2f}% {dso} {sym[:110]}")
        print("  by 64 bytes: " + ", ".join(f"{a:x} {p:.1f}" for a, p in sorted(rest.items(), key=lambda x: -x[1])[:12]))


THREADS = {"hakux.vcpu": "vcpu", "hle-pb": "decode", "hle.render": "render"}


def thread_cpu():
    """CPU time (ms) of the frame's three threads."""
    out = sh(f"for t in /proc/$(pidof {PKG}:native)/task/*; do echo $(cat $t/comm) $(cat $t/schedstat); done")
    best = {}
    for l in out.splitlines():
        w = l.split()
        if len(w) == 4 and w[0] in THREADS:
            best[THREADS[w[0]]] = max(best.get(THREADS[w[0]], 0), int(w[1]) / 1e6)
    return best


def draws():
    """The decoder's count of frames and draws, and when it logged it."""
    import re
    for _ in range(20):
        for l in reversed(sh("logcat -d -v epoch | grep 'hakuX-hle-pb' | grep ' swaps ' | tail -3").splitlines()):
            m = re.search(r"^ *([0-9.]+) .* swaps (\d+) draws (\d+)", l)
            if m:
                return float(m[1]), int(m[2]), int(m[3])
        time.sleep(1)
    print(why_gone())
    raise SystemExit("error: the scene draws nothing")


def why_gone():
    return sh("logcat -d -b all -v time | grep -iE 'am_|ActivityManager|ActivityTaskManager|hakux|libc |DEBUG|AndroidRuntime|Zygote|lowmemory|lmkd' | "
              "grep -vE 'hakuX-hle-|CompatibilityChange|wm_' | tail -70 | cut -c1-260")


def starts(iso, times=20):
    """The program started over and over: each must be running and drawing a few seconds later."""
    files = f"/data/data/{PKG}/files"
    run("hello", iso, 4)
    bad = 0
    for i in range(times):
        sh(f"am force-stop {PKG}; logcat -c")
        started = sh(f"am start -W -n {PKG}/com.rfandango.haku_x.NativeCoreActivity --es dvdUri 'file://{files}/hello.iso'")
        time.sleep(3)
        if "first kernel call" not in sh("logcat -d") or not sh(f"pidof {PKG}:native").strip():
            bad += 1
            print(f"start {i} ended:", sh("logcat -d -b all -v time | grep -E 'exited due to|Fatal signal|FATAL' | tail -3").strip())
            if "surfaceflinger" in sh("logcat -d -b all | grep 'Fatal signal'"):    # the test's Android, not the app
                print(sh("logcat -d -b crash | grep -E '>>>|Abort message|#[0-9][0-9] ' | head -24 | cut -c1-200"))
                print(sh("logcat -d -b all -v time | grep -iE 'surfaceflinger|swiftshader|gralloc|hwc' | head -40 | cut -c1-220"))
                raise SystemExit("error: the test phone's surfaceflinger ended")
    print(f"starts: {times - bad} of {times} ran")


def scene(iso, apks, times=5):
    """The heavy scene: CPU time a frame by thread, with each APK turn about on this same machine."""
    print("\n=== scene")
    files = f"/data/data/{PKG}/files"
    run("scene", iso, 15)
    profile("scene", 10)
    result = {}
    for name, apk in apks * times:
        if len(apks) > 1:
            adb("install", "-r", "-d", apk)
        sh(f"am force-stop {PKG}; sleep 1; logcat -c")
        sh(f"am start -W -n {PKG}/com.rfandango.haku_x.NativeCoreActivity --es dvdUri 'file://{files}/scene.iso'")
        time.sleep(9)
        d0, c0, t0 = draws(), thread_cpu(), time.time()
        time.sleep(8)
        d1, c1, t1 = draws(), thread_cpu(), time.time()
        if d1[1] <= d0[1] or d1[0] <= d0[0]:
            print(f"error: scene {name} stopped at frame {d1[1]}:", d0, d1, c0, c1)
            print(sh("logcat -d -v time | grep -E 'hakuX' | grep -E 'HANG|hang|stop|Fatal|x86mmio|x87|guest|fault' | tail -30 | cut -c1-900"))
            print(sh("logcat -d -v time | grep -E 'hakuX' | tail -25 | cut -c1-400"))
            result.setdefault(name + " stopped", []).append((0, {}))
            continue
        fps = (d1[1] - d0[1]) / (d1[0] - d0[0])
        per = {k: (c1[k] - c0[k]) / (fps * (t1 - t0)) for k in c0 if k in c1}
        print(f"scene {name}: {fps:.1f} fps, {(d1[2] - d0[2]) / max(1, d1[1] - d0[1]):.0f} draws a frame; ms a frame: " + ", ".join(f"{k} {v:.3f}" for k, v in per.items()))
        result.setdefault(name, []).append((fps, per))
    for name, r in result.items():
        print(f"scene best {name}: {max(f for f, _ in r):.1f} fps; " + ", ".join(f"{k} {min(p[k] for _, p in r):.3f} ms" for k in r[0][1]) + f" ({len(r)} runs)")


def late(name, iso, apks, times=4):
    """A light program that keeps 60 a second: the frames shown late with each APK, turn about."""
    import re
    files, count = f"/data/data/{PKG}/files", {}
    for build, apk in apks * times:
        adb("install", "-r", "-d", apk)
        sh(f"am force-stop {PKG}; sleep 1; logcat -c")
        sh(f"am start -W -n {PKG}/com.rfandango.haku_x.NativeCoreActivity --es dvdUri 'file://{files}/{name}.iso'")
        time.sleep(35)
        log = sh("logcat -d | grep -E 'hakuX-hle-(fps|hitch)'")
        frames = sum(int(n) for n in re.findall(r"fps \((\d+) frames", log))
        shown = [int(f) for f in re.findall(r"stutter #\d+ frame (\d+):", log)]
        c = count.setdefault(build, [0, 0])
        c[0] += sum(f > 60 for f in shown)      # (the first second: the start's own work)
        c[1] += frames
    for build, (n, frames) in count.items():
        print(f"{name} {build}: {n} late frames of {frames} ({1000 * n / max(1, frames):.2f} in a thousand)")


def prefs(**ints):
    """The app's settings (numbers and switches), written while it isn't running."""
    import re
    path = f"/data/data/{PKG}/shared_prefs/x1box_prefs.xml"
    sh(f"am force-stop {PKG}")
    s = sh(f"cat {path} 2>/dev/null")
    if "<map" not in s or "<map />" in s:
        s = "<?xml version='1.0' encoding='utf-8' standalone='yes' ?>\n<map>\n</map>\n"
    for k, v in ints.items():
        s = re.sub(rf'\s*<(int|boolean) name="{k}"[^>]*/>', "", s)
        tag = f'<boolean name="{k}" value="{str(v).lower()}" />' if isinstance(v, bool) else f'<int name="{k}" value="{v}" />'
        s = s.replace("</map>", f"    {tag}\n</map>")
    open("/tmp/prefs.xml", "w").write(s)
    sh(f"mkdir -p $(dirname {path})")
    adb("push", "/tmp/prefs.xml", path)
    sh(f"chown -R $(stat -c %u:%g /data/data/{PKG}) $(dirname {path}); chmod 660 {path}; restorecon -R $(dirname {path})")


def edge_lines():
    """The picture's four edges on the screen (4:3 in its middle): how far each one's outermost line is from
    the picture's own colour, 0 to 255 (the nearest tenth of it: the app's on-screen buttons lie over parts)."""
    from PIL import Image
    im = Image.open(io.BytesIO(adb("exec-out", "screencap", "-p", raw=True))).convert("RGB")
    w, h = im.size
    x0, x1 = (w - h * 4 // 3) // 2, (w + h * 4 // 3) // 2 - 1
    inside = im.getpixel((w // 2, h // 2))
    far = lambda ps: sorted(max(abs(a - b) for a, b in zip(p, inside)) for p in ps)[len(ps) // 10]
    ys, xs = range(h // 4, h * 3 // 4, 7), range(w // 3, w * 2 // 3, 7)
    return inside, {"left": far([im.getpixel((x0, y)) for y in ys]), "right": far([im.getpixel((x1, y)) for y in ys]),
                    "top": far([im.getpixel((x, 0)) for x in xs]), "bottom": far([im.getpixel((x, h - 1)) for x in xs])}


def edges(name, iso, base):
    """The picture's edges at three times the console's resolution: no line of what was under it."""
    print(f"\n=== {name}")
    files, bad = f"/data/data/{PKG}/files", []
    adb("push", iso, "/data/local/tmp/d.iso")
    for apk, build in ([(base, "before")] if base else []) + [(sys.argv[1], "now")]:
        adb("install", "-r", "-d", apk)
        sh(f"mkdir -p {files}; cp /data/local/tmp/d.iso {files}/{name}.iso; chown $(stat -c %u:%g /data/data/{PKG}) {files} {files}/{name}.iso; restorecon -R {files}")
        prefs(render_scale=3)
        for show in ("notrim", "trim"):
            sh(f"am force-stop {PKG}; setprop debug.hakux.present {show}; logcat -c")
            sh(f"am start -W -n {PKG}/com.rfandango.haku_x.NativeCoreActivity --es dvdUri 'file://{files}/{name}.iso'")
            time.sleep(10)
            for _ in range(5):          # (a slow machine's first picture)
                inside, lines = edge_lines()
                if inside[2] >= 40 and inside[0] <= 80:
                    break
                time.sleep(5)
            print(f"{name} {build} {show}: inside {inside}, lines {lines}")
            if inside[2] < 40 or inside[0] > 80:
                if build == "now":      # (the version before doesn't always start)
                    bad.append(f"{name} {build}: no picture")
            elif build == "now" and max(lines.values()) > 8 and not (show == "notrim" and name.endswith("short")):
                bad.append(f"{name} {show}: a line at the edge {lines}")
        print(sh("logcat -d -v brief | grep -E 'present:|sound:|Fatal' | cut -c1-200 | head -8"))
    sh("setprop debug.hakux.present ''")
    prefs(render_scale=1)
    if bad:
        raise SystemExit("error: " + "; ".join(bad))


def walls(name, iso):
    """Two walls far away, the blue one a step or two of depth in front of the red (meshes-: each with its own
    matrix, xbox_meshes.py): how much red shows through."""
    from PIL import Image
    print(f"\n=== {name}")
    files, share = f"/data/data/{PKG}/files", {}
    adb("push", iso, "/data/local/tmp/d.iso")
    sh(f"mkdir -p {files}; cp /data/local/tmp/d.iso {files}/{name}.iso; chown $(stat -c %u:%g /data/data/{PKG}) {files} {files}/{name}.iso; restorecon -R {files}")
    for scale in (1, 3):
        prefs(render_scale=scale)
        # before plus.7, plus.7, a GPU without 24-bit depth, now
        for caps in ("-zrev,-zproj", "+zrev,-zproj", "-zrev", "+zrev") if name.startswith("meshes") else ("-zrev,-zproj", "+zrev"):
            sh(f"am force-stop {PKG}; setprop debug.hakux.caps '{caps}'; logcat -c")
            sh(f"am start -W -n {PKG}/com.rfandango.haku_x.NativeCoreActivity --es dvdUri 'file://{files}/{name}.iso'")
            time.sleep(12)
            seen = []
            for _ in range(12):
                im = Image.open(io.BytesIO(adb("exec-out", "screencap", "-p", raw=True))).convert("RGB")
                w, h = im.size
                px = list(im.crop((w // 2 - h // 3, h // 4, w // 2 + h // 3, h * 3 // 4)).getdata())
                red, blue = sum(r > 100 and r > b for r, _, b in px), sum(b > 100 and b >= r for r, _, b in px)
                seen.append((red, blue))
                time.sleep(0.4)
            red, blue = (sum(x) for x in zip(*seen))
            share[scale, caps] = red / max(1, red + blue)
            print(f"{name} {scale}x {caps}: red shows in {100 * share[scale, caps]:.2f}% of the wall; each picture's red and blue: {seen}")
            print(sh("logcat -d -v brief | grep 'projection ' | tail -5 | cut -c1-200").strip())
            if red + blue < 100000:
                picture()
                print(sh("logcat -d -v brief | grep -E 'hakuX' | tail -25 | cut -c1-240"))
                raise SystemExit("error: walls: no picture")
    sh("setprop debug.hakux.caps ''")
    prefs(render_scale=1)
    if max(share[s, "+zrev"] for s in (1, 3)) > 0.0005:
        raise SystemExit(f"error: {name}: the one behind shows")


def many(name, iso, pictures=130):
    """The walls, many pictures of each: where the red shows."""
    from PIL import Image
    print(f"\n=== many {name}")
    files = f"/data/data/{PKG}/files"
    adb("push", iso, "/data/local/tmp/d.iso")
    sh(f"mkdir -p {files}; cp /data/local/tmp/d.iso {files}/{name}.iso; chown $(stat -c %u:%g /data/data/{PKG}) {files} {files}/{name}.iso; restorecon -R {files}")
    prefs(render_scale=3)
    for caps in ("+zrev,-zproj", "+zrev", "+zrev,-zproj", "+zrev"):
        sh(f"am force-stop {PKG}; setprop debug.hakux.caps '{caps}'; logcat -c")
        sh(f"am start -W -n {PKG}/com.rfandango.haku_x.NativeCoreActivity --es dvdUri 'file://{files}/{name}.iso'")
        time.sleep(12)
        bad = 0
        for n in range(pictures):
            im = Image.open(io.BytesIO(adb("exec-out", "screencap", "-p", raw=True))).convert("RGB")
            w, h = im.size
            box = im.crop((w // 2 - h // 3 - 60, h // 8, w // 2 + h // 3 + 60, h * 7 // 8))
            red = sum(r > 100 and r > b for r, _, b in box.getdata())
            if red > 400:
                bad += 1
                if bad <= 4:
                    small = box.resize((100, 28), Image.NEAREST)
                    print(f"{name} {caps} picture {n}: {red} red")
                    for y in range(28):
                        print("  |" + "".join("R" if p[0] > 100 and p[0] > p[2] else "b" if p[2] > 100 else "." for p in (small.getpixel((x, y)) for x in range(100))))
        print(f"{name} {caps}: {bad} of {pictures} pictures with red")
        print(sh("logcat -d -v brief | grep -E 'projection ' | tail -5 | cut -c1-200").strip())
    sh("setprop debug.hakux.caps ''")
    prefs(render_scale=1)


def filters(name):
    """The ways a picture smaller than the screen is scaled up (the program running stays): each one the same
    picture as bilinear's but for the edges, which FSR, SGSR and the sharpening leave steeper."""
    from PIL import Image, ImageChops, ImageStat
    print(f"\n=== the upscaling filters, on {name}")
    seen, bad = {}, []
    for show in ("bilinear", "fsr sharp50", "sgsr", "fsr", "bilinear sharp100", "fsr sharp100", "bilinear"):
        sh(f"setprop debug.hakux.present '{show} notrim'; logcat -c")
        for _ in range(5):              # (the program clears its screen when it is full: a few lines later)
            time.sleep(5)
            im = Image.open(io.BytesIO(adb("exec-out", "screencap", "-p", raw=True))).convert("L").crop((330, 60, 950, 400))
            px, (w, h) = im.load(), im.size
            steep = sorted((abs(px[x + 1, y] - px[x, y]) for y in range(0, h, 2) for x in range(w - 1)), reverse=True)
            off = ImageStat.Stat(ImageChops.difference(im, seen.get("bilinear", im))).mean[0]
            edge = sum(steep[:2000]) / 2000
            if off <= 12 and edge >= 5:
                break
        seen[show] = im
        print(f"filter {show}: {off:.2f} from bilinear, edges {edge:.1f}; " +
              sh("logcat -d -v brief | grep -oE 'present: .* into .*' | tail -1").strip())
        if off > 12 or edge < 2:
            bad.append(show)
        if show == "fsr sharp50":
            picture()
    sh("setprop debug.hakux.present ''")
    if bad:
        raise SystemExit("error: filters: " + ", ".join(bad))


def bench(iso):
    """The timed program (xbox_bench), and where the core's time goes in it (simpleperf, when Android has it)."""
    print("\n=== bench")
    run("bench", iso, 3)
    profile("bench", 25)
    end = time.time() + 240
    while time.time() < end and "bench done" not in sh("logcat -d"):
        time.sleep(3)
    print(sh("logcat -d -v brief | grep -oE 'bench [a-z0-9_]+ .*'"))
    print(sh("which simpleperf; ps -T -o TID,PRI,NI,PCPU,CMD -p $(pidof io.github.gu12lherme.hakuxplus:native) | sort -k4 -n -r | head -40"))


def versus(iso, before, rounds):
    """The timed program by turns with the APK before and this one, on the same machine: one run of each says
    nothing about a difference of a few milliseconds."""
    files, took = f"/data/data/{PKG}/files", {}
    adb("push", iso, "/data/local/tmp/d.iso")
    for _ in range(rounds):
        for build, apk in (("before", before), ("now", sys.argv[1])):
            adb("install", "-r", "-d", apk)
            sh(f"mkdir -p {files}; cp /data/local/tmp/d.iso {files}/bench.iso; chown $(stat -c %u:%g /data/data/{PKG}) {files} {files}/bench.iso; restorecon -R {files}")
            for _ in range(2):
                sh(f"am force-stop {PKG}; logcat -c")
                sh(f"am start -W -n {PKG}/com.rfandango.haku_x.NativeCoreActivity --es dvdUri 'file://{files}/bench.iso'")
                end = time.time() + 90
                while time.time() < end and "bench done" not in sh("logcat -d"):
                    time.sleep(1)
                for test, us in re.findall(r"bench (\w+) (\d+) us", sh("logcat -d -v brief")):
                    took.setdefault(test, {}).setdefault(build, []).append(int(us))
    for test, t in took.items():
        b, n = sorted(t.get("before", [])), sorted(t.get("now", []))
        if b and n:
            mb, mn = b[len(b) // 2], n[len(n) // 2]
            print(f"versus {test}: before best {b[0]} middle {mb}; now best {n[0]} middle {mn} us; "
                  f"best {(n[0] / b[0] - 1) * 100:+.1f}%, middle {(mn / mb - 1) * 100:+.1f}% ({len(b)} and {len(n)} runs)")


def main():
    only = open("tools/ci/core_only").read().split() if os.path.exists("tools/ci/core_only") else []
    adb("root", check=False); time.sleep(2)
    subprocess.run(["adb", "connect", "localhost:5555"], capture_output=True)
    print(sh("getprop ro.build.fingerprint; getprop ro.product.cpu.abilist; getprop ro.hardware.vulkan; id"))
    print(adb("install", "-r", sys.argv[1]).strip())
    sh("settings put global hidden_api_policy 1; settings put secure immersive_mode_confirmations confirmed")
    for iso in sorted(glob.glob(os.path.join(sys.argv[2], "*.iso")), key=lambda p: (not p.endswith("hello.iso"), p)):
        name = os.path.basename(iso)[:-4]
        if only and name not in only:
            continue
        if name == "bench":
            bench(iso)
            if glob.glob("base/*.apk"):
                versus(iso, sorted(glob.glob("base/*.apk"))[0], 6)
            continue
        if name.startswith("edges-"):
            edges(name, iso, next(iter(sorted(glob.glob("base/*.apk"))), None))
            continue
        if name.startswith(("walls-", "meshes-")):
            (many if os.path.exists("tools/ci/core_many") else walls)(name, iso)
            continue
        if name == "scene":
            base = sorted(glob.glob("base/*.apk"))
            scene(iso, [("before", base[0]), ("now", sys.argv[1])] if base else [("", sys.argv[1])])
            continue
        run(name, iso)
        if name in ("mesh", "triangle"):
            profile(name, 8)
            base = sorted(glob.glob("base/*.apk"))
            if base:
                late(name, iso, [("before", base[0]), ("now", sys.argv[1])])
                adb("install", "-r", "-d", sys.argv[1])
            if name == "mesh":
                run(name, iso)
                report(3)
        if name == "hello":
            modded(name, iso)
            starts(iso)
            if glob.glob("base/*.apk"):
                print("the same with the APK before:")
                adb("install", "-r", "-d", sorted(glob.glob("base/*.apk"))[0])
                starts(iso)
                adb("install", "-r", "-d", sys.argv[1])
            run(name, iso)
            filters(name)
            session(name)


main()
