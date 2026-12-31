#!/usr/bin/env python3
"""The GPU against a real console's: nxdk_pgraph_tests (abaire) run by the APK's core on an arm64 Android,
its pictures kept for gpu_compare.py. gpu_run.py <APK> <tests.iso> <sample-config.json> <golden results> <shard> <shards> <out>

Each suite's pictures land on the emulated hard disk (E:). A test that stops the program (no new picture nor
progress for a while) is skipped from then on, and noted in stopped.txt."""
import json, os, re, subprocess, sys, time

PKG = "io.github.gu12lherme.hakuxplus"
ADB = ["adb", "-s", "localhost:5555"]
apk, iso, sample, golden, shard, shards, out = sys.argv[1:]
shard, shards = int(shard), int(shards)
FILES = f"/data/data/{PKG}/files"
E = f"{FILES}/native/hdd/Partition1/nxdk_pgraph_tests"
STALL, BUDGET = 45, 60 * 60


def adb(*args, check=True, timeout=300):
    r = subprocess.run([*ADB, *args], capture_output=True, timeout=timeout)
    if check and r.returncode:
        raise SystemExit(f"adb {args}: {r.stdout!r} {r.stderr!r}")
    return r.stdout.decode(errors="replace")


def sh(cmd):
    return adb("shell", cmd, check=False)


def patient():
    """The program gives the GPU half a second to copy its picture out, and SwiftShader compiling a new pipeline on
    the runner can take longer (its assertion stops the program): 2.9 s."""
    b = open(iso, "rb").read()
    n = b.count(b"\xaa\xe3\xda\x15")
    open(iso, "wb").write(b.replace(b"\xaa\xe3\xda\x15", b"\xff\xff\xff\x7f"))
    print(f"the copy's wait made longer at {n} places")


def mine():
    """This shard's suites: the largest first, each to the shard with the least so far."""
    suites = json.load(open(sample))["test_suites"]
    only = os.environ.get("ONLY", "").split(",") if os.environ.get("ONLY") else None
    count = {s: sum(1 for t in v if t != "skipped") for s, v in suites.items()
             if s != "PVIDEO" and (not only or s in only)}
    load, own = [0] * shards, []
    for s, n in sorted(count.items(), key=lambda x: (-x[1], x[0])):
        k = load.index(min(load))
        load[k] += n + 3
        if k == shard:
            own.append(s)
    return {s: [t for t in suites[s] if t != "skipped"] for s in own}


def config(suites, done):
    c = {"settings": {"enable_progress_log": True, "enable_autorun_immediately": True, "enable_shutdown_on_completion": False,
                      "skip_tests_by_default": True, "delay_milliseconds_before_exit": 0,
                      "output_directory_path": "e:/nxdk_pgraph_tests"}, "test_suites": {}}
    for s, tests in suites.items():
        left = [t for t in tests if (s, t) not in done]
        if left:
            c["test_suites"][s] = {t: {"skipped": False} for t in left}
    open("/tmp/config.json", "w").write(json.dumps(c))
    sh(f"mkdir -p {E}; rm -f {E}/pgraph_progress_log.txt")
    adb("push", "/tmp/config.json", f"{E}/nxdk_pgraph_tests_config.json")
    sh(f"chown -R $(stat -c %u:%g /data/data/{PKG}) {FILES}; restorecon -R {FILES}")
    return sum(len(v) for v in c["test_suites"].values())


def log():
    return sh(f"cat {E}/pgraph_progress_log.txt 2>/dev/null")


def started(text):
    """Every test the log says it started, in order."""
    return re.findall(r"^Starting (?:\[\d+/\d+\] )?(.+?)::(.+?)\s*$", text, re.M)


adb("root", check=False); time.sleep(2)
subprocess.run(["adb", "connect", "localhost:5555"], capture_output=True)
print(adb("install", "-r", apk).strip())
for l in open("tools/ci/gpu_props").read().splitlines() if os.path.exists("tools/ci/gpu_props") else []:
    sh("setprop " + l)                  # the renderer's debug properties
sh("settings put global hidden_api_policy 1; settings put secure immersive_mode_confirmations confirmed")
sh(f"mkdir -p {FILES}")
patient()
adb("push", iso, "/data/local/tmp/d.iso")
sh(f"cp /data/local/tmp/d.iso {FILES}/tests.iso; rm /data/local/tmp/d.iso")
# the app's settings: every draw made, its shaders waited for (the setting on leaves draws out till they're
# compiled, and a test's picture is its first frame); its render scale: what the pictures lose, or gain, by it
scale = int(os.environ.get("SCALE") or 1)
path = f"/data/data/{PKG}/shared_prefs/x1box_prefs.xml"
open("/tmp/prefs.xml", "w").write("<?xml version='1.0' encoding='utf-8' standalone='yes' ?>\n<map>\n"
                                  '    <boolean name="async_shaders" value="false" />\n'
                                  f'    <int name="render_scale" value="{scale}" />\n    <int name="anisotropy" value="0" />\n</map>\n')
sh(f"mkdir -p $(dirname {path})")
adb("push", "/tmp/prefs.xml", path)
sh(f"chown -R $(stat -c %u:%g /data/data/{PKG}) $(dirname {path}); chmod 660 {path}; restorecon -R $(dirname {path})")
print("render scale", scale)
suites, done, stopped, end = mine(), set(), [], time.time() + BUDGET
print("suites:", {s: len(t) for s, t in suites.items()})
first = True
while time.time() < end:
    sh(f"am force-stop {PKG}; logcat -c")
    left = config(suites, done)
    if not left:
        break
    print(f"--- {left} tests to run", flush=True)
    sh(f"am start -W -n {PKG}/com.rfandango.haku_x.NativeCoreActivity --es dvdUri 'file://{FILES}/tests.iso'")
    # properties that act on a change after the app's first look at them (hle_prop_new)
    for k in range(12 if os.environ.get("LOOK") else 0):
        time.sleep(0.3)
        sh(f"setprop debug.hakux.pbdraws {1000000 + k}")
    seen, since, text = -1, time.time(), ""
    while time.time() < end:
        time.sleep(3)
        text = log()
        if len(text) != seen:
            seen, since = len(text), time.time()
        if "Testing completed normally" in text or time.time() - since > STALL:
            break
        if not sh(f"pidof {PKG}:native").strip() and time.time() - since > 10:
            break
    if first:
        first = False
        print("the log begins:", text[:1500])
    tests = started(text)
    done.update(tests)
    if "Testing completed normally" in text:
        print("done:", len(tests))
        break
    if not tests:
        print("no test started"); print(sh("logcat -d | grep hakuX | grep -vE 'per s:|kicks 0' | tail -60 | cut -c1-300"))
        break
    stopped.append("::".join(tests[-1]))
    # a suite that stops the program three times: the rest of it is left out
    if sum(x.startswith(tests[-1][0] + "::") for x in stopped) == 3:
        done.update((tests[-1][0], t) for t in suites.get(tests[-1][0], []))
        print("the rest of", tests[-1][0], "left out")
    print("stopped at", stopped[-1], "after", len(tests), flush=True)
    print(sh("logcat -d | grep -iE 'hakuX' | grep -v HANG | grep -iE 'fatal|assert|fault|stop|unhandled|not ' | tail -12 | cut -c1-400"))
    print(sh("logcat -d | grep -E 'hakuX' | grep -vE 'HANG|per s|kicks|-imports|-stats|ff3d' | tail -8 | cut -c32-330"))
    print(sh("logcat -d | grep -E 'native-dbg' | tail -4 | cut -c32-400"))
    print("what the core says of the stop:")
    print(sh("logcat -d | grep hakuX | grep -E 'frontier|HANG started|native-trace|dpc|DPC|halted|older look|emptied' | tail -60 | cut -c32-1100"))
    print(sh("logcat -d | grep -E 'DEBUG|libc ' | tail -25 | cut -c1-200"))
if os.environ.get("ONLY"):              # a few suites: what the renderer said
    print(sh("logcat -d | grep -E 'hakuX-hle-(pb|back|front|pipe)' | grep -vE 'per s|kicks|not reached|HANG' | cut -c1-260 | tail -150"))
print(sh("logcat -d | grep hakuX | grep -iE 'unsupported|unknown|not ' | cut -c30-260 | sort | uniq -c | sort -rn | head -40"))
os.makedirs(out, exist_ok=True)
sh(f"cd {E} && tar cf /data/local/tmp/r.tar --exclude='*.bin' --exclude='*.raw' .")
adb("pull", "/data/local/tmp/r.tar", "/tmp/r.tar", timeout=900)
subprocess.run(["tar", "xf", "/tmp/r.tar", "-C", out], check=True)
open(os.path.join(out, f"stopped-{shard}.txt"), "w").write("\n".join(stopped) + "\n")
open(os.path.join(out, f"ran-{shard}.txt"), "w").write("\n".join("::".join(t) for t in sorted(done)) + "\n")
print("pictures:", sum(len(f) for _, _, f in os.walk(out)), "stopped:", stopped)
