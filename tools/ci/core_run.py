#!/usr/bin/env python3
"""The APK's core on an arm64 Android, running Xbox programs: core_run.py hakuX-Plus.apk <folder of .iso>"""
import glob, io, os, subprocess, sys, time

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
    print(sh("logcat -d -v brief | grep -E '^[A-Z]/(hakuX|libc |DEBUG|AndroidRuntime)' | grep -vE 'queue family|per s:|ff3d=|kicks 0 |-imports|picks frames|vk: ' | cut -c1-240 | head -45"))


def main():
    adb("root", check=False); time.sleep(2)
    subprocess.run(["adb", "connect", "localhost:5555"], capture_output=True)
    print(sh("getprop ro.build.fingerprint; getprop ro.product.cpu.abilist; getprop ro.hardware.vulkan; id"))
    print(adb("install", "-r", sys.argv[1]).strip())
    sh("settings put global hidden_api_policy 1; settings put secure immersive_mode_confirmations confirmed")
    for iso in sorted(glob.glob(os.path.join(sys.argv[2], "*.iso")), key=lambda p: (not p.endswith("hello.iso"), p)):
        run(os.path.basename(iso)[:-4], iso)


main()
