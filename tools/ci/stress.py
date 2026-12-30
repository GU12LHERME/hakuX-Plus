#!/usr/bin/env python3
"""The same programs started over and over, for the failures that come once in hundreds: a start that ends, or a
picture that stops. stress.py <apk> <folder of ISOs> <minutes> <program>...; says all the core knows of each."""
import collections, os, re, subprocess, sys, time

ADB, PKG = ["adb", "-s", "localhost:5555"], "io.github.gu12lherme.hakuxplus"
apk, isos, minutes, programs = sys.argv[1], sys.argv[2], float(sys.argv[3]), sys.argv[4:]


def adb(*a, check=False, timeout=200):
    r = subprocess.run([*ADB, *a], capture_output=True, timeout=timeout)
    if check and r.returncode:
        raise SystemExit(f"adb {a}: {r.stdout!r} {r.stderr!r}")
    return r.stdout.decode(errors="replace")


def sh(cmd):
    return adb("shell", cmd)


def frames():
    """The frames the decoder counted at each of its lines (one a second)."""
    return [int(m[1]) for m in re.finditer(r" swaps (\d+) draws ", sh("logcat -d -s hakuX-hle-pb | grep ' swaps ' | tail -4"))]


adb("root"); time.sleep(2)
subprocess.run(["adb", "connect", "localhost:5555"], capture_output=True)
print(adb("install", "-r", apk, check=True).strip())
files = f"/data/data/{PKG}/files"
sh(f"settings put global hidden_api_policy 1; settings put secure immersive_mode_confirmations confirmed; logcat -G 8M; mkdir -p {files}")
for p in programs:
    adb("push", f"{isos}/{p}.iso", "/data/local/tmp/d.iso", check=True)
    sh(f"cp /data/local/tmp/d.iso {files}/{p}.iso")
sh(f"chown $(stat -c %u:%g /data/data/{PKG}) {files} {files}/*.iso; restorecon -R {files}")
end, n, bad = time.time() + 60 * minutes, collections.Counter(), collections.Counter()
while time.time() < end:
    p = programs[sum(n.values()) % len(programs)]
    n[p] += 1
    sh(f"am force-stop {PKG}; logcat -c")
    sh(f"am start -W -n {PKG}/com.rfandango.haku_x.NativeCoreActivity --es dvdUri 'file://{files}/{p}.iso'")
    time.sleep(5)
    f, what = frames(), None
    if not sh(f"pidof {PKG}:native").strip():
        what = "ended"
    elif len(f) < 2 or f[-1] == f[-2]:
        time.sleep(4)                   # slow, or stopped?
        g = frames()
        what = None if g and f and g[-1] > f[-1] or (g and not f and g[-1] > 2) else f"stopped at {f} {g}"
    if what:
        bad[p, what.split()[0]] += 1
        print(f"\n===== {p}, start {n[p]}: {what}", flush=True)
        if sum(bad.values()) <= 6:
            print(sh("logcat -d -b all -v time | grep -E 'exited due|Fatal signal|FATAL|backtrace|  #[0-9]' | tail -30 | cut -c1-200"))
            print(sh("logcat -d -v time | grep hakuX | grep -E 'HANG|hang|stop|x86mmio|fault|irq|intr|wait' | head -40 | cut -c1-1200"))
            print(sh("logcat -d -v time | grep hakuX | grep -vE 'HANG|hang' | tail -40 | cut -c1-500"))
            for t in sh(f"ls /proc/$(pidof {PKG}:native)/task").split():
                s = sh(f"cd /proc/$(pidof {PKG}:native)/task/{t}; echo $(cat comm) $(cat wchan) $(cut -d' ' -f3,14,15 stat) $(cat syscall)").strip()
                print("  ", t, s[:200])
print(f"\nstarts: {dict(n)}; failed: { {' '.join(k): v for k, v in bad.items()} }")
if bad:
    raise SystemExit("::error::" + "; ".join(f"{k[0]} {k[1]} {v} of {n[k[0]]}" for k, v in bad.items()))
