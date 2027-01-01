#!/usr/bin/env python3
"""The release APK on an emulator, by its screen: setup, library, Mods & cheats.

    python3 tools/ci/app_smoke.py hakuX-Plus.apk

Two made-up discs (an XBE header and a section, no game's code) stand for games: one for a published
patch and an imported one, one whose key has mods in the app. Needs a rooted emulator with a network.
"""
import os, re, struct, subprocess, sys, tempfile, time, urllib.request
import xml.etree.ElementTree as ET

PKG = "io.github.gu12lherme.hakuxplus"
HERE = os.path.dirname(os.path.abspath(__file__))
CATALOG = os.path.join(HERE, "../../android/app/src/main/assets/patch_catalog.tsv")
PATCHED = "41560047"   # a listed patch that looks for its bytes
OWN = "41560035"       # mods/41560035.1


def adb(*args, check=True, timeout=120):
    r = subprocess.run(["adb", *args], capture_output=True, text=True, errors="replace", timeout=timeout)
    if check and r.returncode:
        raise SystemExit(f"adb {' '.join(args)}: {r.stdout}{r.stderr}")
    return r.stdout


def sh(cmd, check=True):
    return adb("shell", cmd, check=check)


def xbe(title, text):
    """An XBE with one section holding text: what the library and the patches read of one."""
    h = bytearray(0x1000)
    base = 0x10000
    h[0:4] = b"XBEH"
    put = lambda at, *v: struct.pack_into("<%dI" % len(v), h, at, *v)
    put(0x104, base, 0x1000, 0x1000 + len(text), 0x178)
    put(0x118, base + 0x200, 1, base + 0x600)
    put(0x200, 0x1EC, 0, int(title, 16))
    name = "Smoke test".encode("utf-16-le")
    h[0x20C:0x20C + len(name)] = name
    put(0x200 + 0xA0, 7)
    put(0x200 + 0xAC, 1)
    put(0x600, 6, base + 0x1000, len(text), 0x1000, len(text), base + 0x700)
    h[0x700:0x706] = b".text\0"
    return bytes(h) + text


def iso(files):
    """An XISO with the files in its root (one directory sector, a chain of right children)."""
    sector, table, data = 34, b"", b""
    for i, (name, body) in enumerate(files):
        entry = struct.pack("<HHIIBB", 0, 0, sector, len(body), 0x80, len(name)) + name.encode()
        entry += b"\xff" * (-len(entry) % 4)
        if i + 1 < len(files):
            entry = entry[:2] + struct.pack("<H", (len(table) + len(entry)) // 4) + entry[4:]
        table += entry
        body += bytes(-len(body) % 2048)
        data += body
        sector += len(body) // 2048
    vd = b"MICROSOFT*XBOX*MEDIA" + struct.pack("<II", 33, 2048)
    vd = vd.ljust(0x7EC, b"\0") + b"MICROSOFT*XBOX*MEDIA"
    return bytes(0x10000) + vd + table.ljust(2048, b"\xff") + data


def nodes():
    for _ in range(6):
        out = sh("uiautomator dump /sdcard/ui.xml >/dev/null 2>&1; cat /sdcard/ui.xml; rm -f /sdcard/ui.xml", check=False)
        if "<hierarchy" in out:
            try:
                return list(ET.fromstring(out[out.index("<?xml") if "<?xml" in out else out.index("<hierarchy"):]).iter("node"))
            except ET.ParseError:
                pass
        time.sleep(1)
    return []


def said(n):
    return n.get("text") or n.get("content-desc") or ""


def texts():
    return [t for t in map(said, nodes()) if t]


def show(what):
    print(f"--- {what}")
    for t in texts():
        print("   |", t.replace("\n", " / "))
    sys.stdout.flush()


def find(pattern):
    for n in nodes():
        if re.fullmatch(pattern, said(n), re.I | re.S):
            return n
    return None


def alive():
    if PKG not in sh("ps -A -o NAME", check=False):
        fail("the app isn't running")


def fail(why):
    print("error:", why)
    show("on the screen")
    print(sh("logcat -d -b crash | tail -60", check=False))
    print(sh("logcat -d | grep -iE 'hakux' | tail -40", check=False))
    raise SystemExit(1)


def wait(pattern, seconds=90, scroll=False):
    end = time.time() + seconds
    while time.time() < end:
        n = find(pattern)
        if n is not None:
            return n
        if scroll:
            sh("input swipe 500 1700 500 900 400")
        time.sleep(0.5)
    fail(f"not on the screen: {pattern}")


def tap(n, ms=0):
    if isinstance(n, str):
        n = wait(n)
    x0, y0, x1, y1 = map(int, re.findall(r"\d+", n.get("bounds")))
    x, y = (x0 + x1) // 2, (y0 + y1) // 2
    sh(f"input swipe {x} {y} {x} {y} {ms}" if ms else f"input tap {x} {y}")
    time.sleep(1.2)


def in_storage(*path):
    """In the system's file picker: from the phone's storage through path."""
    time.sleep(2)
    if find(re.escape(path[0])) is None:
        tap("Show roots")
        show("the picker's roots")
        # the drawer's own is the last: the path behind it names the phone too
        tap([n for n in nodes() if re.fullmatch(r"(Android SDK built for.*|sdk_gphone.*|Internal storage)", said(n))][-1])
    for p in path:
        tap(wait(re.escape(p), scroll=False))


def mod_text(key, pattern):
    root = f"/data/data/{PKG}/files/user_mods/{key}"
    end = time.time() + 40
    while time.time() < end:
        for name in sh(f"ls {root} 2>/dev/null", check=False).split():
            if re.fullmatch(pattern, name):
                return sh(f"cat {root}/{name}/mod.txt")
        time.sleep(1)
    fail(f"no mod {pattern} in {root}")


def main():
    apk = sys.argv[1]
    row = next(c for c in (l.rstrip("\n").split("\t") for l in open(CATALOG, encoding="utf-8"))
               if c[0] == PATCHED and c[1] == "60fps")
    jmp = urllib.request.urlopen(row[9], timeout=30).read().decode()
    pairs = [l.strip() for l in jmp.splitlines() if re.fullmatch(r"(?:[0-9A-Fa-f]{2}){8,}", l.strip())]
    find_hex, put_hex = pairs[0], pairs[1]
    body = bytes(0x200) + bytes.fromhex(find_hex) + bytes(0x3000)

    tmp = tempfile.mkdtemp()
    def keep(name, data):
        p = os.path.join(tmp, name)
        open(p, "wb").write(data)
        return p
    ips = b"PATCH" + (0x1100).to_bytes(3, "big") + (2).to_bytes(2, "big") + b"\x90\x90" + b"EOF"

    adb("root"); time.sleep(3); adb("wait-for-device")
    print("abis:", sh("getprop ro.product.cpu.abilist").strip())
    print(adb("install", "-r", apk, timeout=300).strip())
    sh("mkdir -p /sdcard/jogos /sdcard/patches")
    adb("push", keep("a.iso", iso([("default.xbe", xbe(PATCHED, body)), ("other.xbe", xbe(PATCHED, bytes(0x400)))])), "/sdcard/jogos/Disco de teste (USA).iso")
    adb("push", keep("b.iso", iso([("default.xbe", xbe(OWN, bytes(0x400)))])), "/sdcard/jogos/Outro disco.iso")
    adb("push", keep("t.ips", ips), "/sdcard/patches/Meu patch.ips")
    sh("settings put global window_animation_scale 0; settings put global transition_animation_scale 0; settings put global animator_duration_scale 0")
    sh(f"cmd locale set-app-locales {PKG} --user 0 --locales pt-BR")
    sh("logcat -c")

    print(sh(f"am start -W -n {PKG}/com.rfandango.haku_x.LauncherActivity"))
    wait("Bem-vindo ao hakuX Plus")
    show("setup")
    tap("Escolher a pasta de jogos")
    in_storage("jogos")
    tap("Use this folder")
    tap("Allow")
    alive()
    n = find("Concluir")
    if n is not None:
        tap(n)
    wait("Disco de teste")
    time.sleep(3)
    show("library")

    tap(wait("Disco de teste"), ms=900)
    show("a game's menu")
    tap("Mods e cheats")
    wait("Patches publicados para este jogo")
    show("mods and cheats")
    tap("Adicionar")
    m = mod_text(f"{PATCHED}.1", "user-online-60fps-.*")
    print(m)
    old = [(i, a, b) for i, (a, b) in enumerate(zip(bytes.fromhex(find_hex), bytes.fromhex(put_hex))) if a != b]
    want = "0x%08X: %s -> %s" % (0x11200 + old[0][0], " ".join("%02X" % a for _, a, _ in old), " ".join("%02X" % b for _, _, b in old))
    if want.lower() not in m.lower():
        fail(f"the mod should say {want}")
    show("after the published patch")

    tap(wait("Importar patch", scroll=True))
    in_storage("patches", "Meu patch.ips")
    m = mod_text(f"{PATCHED}.1", "user-meu-patch")
    print(m)
    if "0x00011100: 00 00 -> 90 90" not in m:
        fail("the imported mod isn't the patch")
    time.sleep(2)
    show("after the import")
    tap("Excluir")
    show("deleting")
    alive()
    tap("Cancelar|Cancel|Voltar")
    sh("input keyevent BACK")

    tap(wait("Outro disco"), ms=900)
    tap("Mods e cheats")
    wait("60 fps")
    show("a game with mods in the app")
    if find("Patches publicados para este jogo") is not None:
        fail("the 60 fps patch is offered twice")
    tap("60 fps")
    tap(wait("Widescreen \\(16:9\\)", scroll=True))
    print("choices:", sh(f"cat /data/data/{PKG}/files/*mod* 2>/dev/null | head -c 600", check=False))
    sh("input keyevent BACK")
    alive()

    tap(wait("Outro disco"), ms=900)
    tap("Adicionar aos favoritos")
    order = [t for t in texts() if t in ("Outro disco", "Disco de teste")]
    if order[:1] != ["Outro disco"]:
        fail(f"a favourite should come first: {order}")
    tap("Ordem e atualiza\u00e7\u00e3o")
    show("the list's menu")
    tap("Jogados recentemente")
    show("library, a favourite")
    print("play log:", sh(f"cat /data/data/{PKG}/files/play_log.json", check=False))
    tap(wait("Outro disco"), ms=900)
    tap("Adicionar \u00e0 tela inicial")
    time.sleep(2)
    show("the home screen's question")
    tap("Add to home screen|Add automatically|Add")
    time.sleep(2)
    pinned = sh(f"dumpsys shortcut | grep -A3 'game:{OWN}'", check=False)
    print(pinned[:600])
    if "game:" not in pinned:
        fail("no shortcut")
    sh(f"am start -n {PKG}/com.rfandango.haku_x.LauncherActivity")
    wait("Outro disco")
    alive()

    # left with Save and exit (a state made up): the library and the shortcut ask
    states = f"/data/data/{PKG}/files/native/states"
    sh(f"mkdir -p {states}/{OWN}.1; echo x > {states}/{OWN}.1/slot0.hxs; chown -R $(stat -c %u:%g /data/data/{PKG}) {states}; restorecon -R {states}")
    tap(wait("Outro disco"))
    wait("Continuar")
    show("a game left with Save and exit")
    sh("input keyevent BACK")
    wait("Dashboard")
    sh("input keyevent HOME")
    time.sleep(2)
    icon = find("Outro disco")
    if icon is None:
        fail("the shortcut isn't on the home screen")
    tap(icon)
    wait("Do in\u00edcio")
    show("the shortcut of a game left with Save and exit")
    sh("input keyevent BACK")
    sh(f"rm -rf {states}/{OWN}.1; am start -n {PKG}/com.rfandango.haku_x.LauncherActivity")

    crash = sh("logcat -d -b crash", check=False)
    if PKG in crash:
        fail("something crashed")
    print("the app works")
    # the core isn't tested: the emulator's translation of arm64 stops in it. What it says beside
    # hakuX's own release, when that is here, tells the emulator's limits from this build's faults.
    core(PKG)
    if len(sys.argv) > 2:
        print(adb("install", "-r", sys.argv[2], timeout=300).strip())
        core("com.rfandango.haku_x")


def core(pkg):
    print(f"--- the core of {pkg}")
    sh("logcat -c")
    sh(f"am force-stop {pkg}")
    print(sh(f"am start -W -n {pkg}/com.rfandango.haku_x.NativeCoreActivity --es dvdUri 'file:///sdcard/jogos/Outro disco.iso'", check=False))
    time.sleep(12)
    print(sh("logcat -d | grep -E 'libhakuxcore|libSDL3|hakuX|hakux-|SDL  |dlopen|UnsatisfiedLink|Fatal signal|DEBUG  ' | cut -c1-300 | head -60", check=False))


main()
