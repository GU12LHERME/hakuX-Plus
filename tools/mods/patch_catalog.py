#!/usr/bin/env python3
"""patch_catalog.py JAY XGP IDS OUT: the app's list of online patches.

Reads clones of the two public collections of original Xbox XBE patches and
writes one line per patch (assets/patch_catalog.tsv). The app ships the list
only; a patch the user picks is downloaded from its collection, at the commit
listed here, and its SHA-256 compared.

  JAY   https://github.com/JayYardley/Xbox-Magic-Patches-by-Jay  (.JMP)
  XGP   https://github.com/icup321/XboxGraphicalPatches          (.ips, .bps)
  IDS   a list with lines "<title ID in hex> <TAB> <Redump name>", for XGP's
        files, which are named after the game only

Columns: title ID, kind (60fps, wide, ultrawide, other), author, regions,
XBE on the disc, CRC32s of the XBEs it was made for (space separated), notes,
SHA-256, size, URL.

Left out: 720p patches (the emulator's own render scale does it, and they need
128 MB of RAM), 480i, media and hard disk fixes (consoles only), and patches
that make the XBE longer (APPEND: mods can't).
"""
import hashlib
import os
import re
import subprocess
import sys
import urllib.parse

RAW = 'https://raw.githubusercontent.com/%s/%s/%s'
SKIP = re.compile(r'720|1080|480|media|hdd|hard ?d|fatx|region|128 ?mb|64 ?mb|ram |interlac|debug xbe|'
                  r'download|translation|texture|thumbnail|w\.i\.p|stock default', re.I)
# files other than the disc's own XBEs
ELSEWHERE = re.compile(r'TDATA|title update|inis\.viv|not to be applied', re.I)


def head(repo):
    return subprocess.check_output(['git', '-C', repo, 'rev-parse', 'HEAD'], text=True).strip()


def clean(s):
    s = re.sub(r'<[^>]*>', ' ', s)
    return re.sub(r'\s+', ' ', s.replace('"', '')).strip()


def files(root, exts):
    for d, dirs, names in os.walk(root):
        dirs[:] = sorted(x for x in dirs if x not in ('.git', '!OgXHD'))
        for n in sorted(names):
            if n.lower().endswith(exts):
                yield os.path.relpath(os.path.join(d, n), root).replace(os.sep, '/')


def row(repo, commit, path, data, tid, kind, author, region, xbe, crcs, notes):
    url = RAW % (repo, commit, urllib.parse.quote(path))
    return [tid, kind, author, region, xbe, crcs, notes, hashlib.sha256(data).hexdigest(), str(len(data)), url]


def jay(root):
    commit = head(root)
    for p in files(root, ('.jmp',)):
        data = open(os.path.join(root, p), 'rb').read()
        text = data.decode('utf-8', 'replace')
        h = {k: clean(v) for k, v in re.findall(r'^([a-z-]+)=(.*)$', text, re.M)}
        tid = re.match(r'([0-9A-Fa-f]{8})\b', h.get('version', ''))
        kind = re.search(r'\{([^}]*)\}', os.path.basename(p))
        if not tid or not kind or re.search(r'^APPEND', text, re.M):
            continue
        k, notes = kind.group(1).strip().lower(), h.get('notes', '')
        if k.startswith(('720', '480')) or ELSEWHERE.search(notes):
            continue
        if k == 'widescreen':
            k = 'wide'
        elif k.startswith('21x9'):
            k = 'ultrawide'
        elif k == '60fps' or re.search(r'60 ?fps', notes, re.I):
            k = '60fps'
        elif k == 'misc':
            comments = ' '.join(re.findall(r'^#(.*)$', text, re.M)[1:])
            if not notes or SKIP.search(notes + ' ' + comments):
                continue
            k = 'other'
        else:
            continue
        if k != 'other' and re.search(r'720p|1080', notes, re.I):
            continue
        notes = re.sub(r'^(widescreen|60 ?fps)( patch)?[.,]?\s*$', '', notes, flags=re.I)
        # the XBE it names when it isn't default.xbe ("*": each XBE of the disc it fits)
        named = [x for x in re.findall(r'[\w()]+\.xbe', notes) if x.lower() != 'default.xbe']
        xbe = '*' if len(set(named)) > 1 or 'DOA:1' in notes or "both xbe" in notes else named[0] if named else 'default.xbe'
        crcs = ' '.join(x.upper() for x in re.findall(r'\{([0-9A-Fa-f]{8})\}', h.get('version', '')))
        yield row('JayYardley/Xbox-Magic-Patches-by-Jay', commit, p, data, tid.group(1).upper(), k,
                  h.get('author', ''), h.get('region', ''), xbe, crcs, notes)


def norm(s):
    s = re.sub(r'\(.*?\)', '', s).lower()
    return re.sub(r'[^a-z0-9]', '', s.replace('&', 'and'))


def xgp(root, ids):
    commit = head(root)
    names = {}
    for line in open(ids, encoding='utf-8'):
        t, n = line.rstrip('\n').split('\t')[:2]
        if re.search(r'\((USA|World)', n):
            names.setdefault(norm(n), t.upper())
    kinds = {'16-9 Widescreen Patches': 'wide', '60 FPS Patches': '60fps'}
    for p in files(root, ('.ips', '.bps')):
        folder, _, name = p.partition('/')
        if folder not in kinds:
            continue
        tid = names.get(norm(name.rsplit('.', 1)[0]))
        if not tid:
            print('no title ID:', name, file=sys.stderr)
            continue
        xbe = re.search(r'Apply to ([^)]+\.xbe)\)', name, re.I)
        notes = '; '.join(x for x in re.findall(r'\(([^)]*)\)', name.rsplit('.', 1)[0])
                          if not re.fullmatch(r'(60 FPS|16-9 Widescreen) Patch|Apply to .*', x))
        data = open(os.path.join(root, p), 'rb').read()
        yield row('icup321/XboxGraphicalPatches', commit, p, data, tid, kinds[folder], 'XboxGraphicalPatches',
                  'USA', xbe.group(1) if xbe else 'default.xbe', '', notes)


def main():
    a, b, ids, out = sys.argv[1:5]
    rows = list(jay(a))
    have = {(r[0], r[1]) for r in rows}
    rows += [r for r in xgp(b, ids) if (r[0], r[1]) not in have]
    order = {'60fps': 0, 'wide': 1, 'ultrawide': 2, 'other': 3}
    rows.sort(key=lambda r: (r[0], order[r[1]], r[2], r[9]))
    with open(out, 'w', encoding='utf-8', newline='\n') as f:
        f.write('# hakuX Plus: online patches, by tools/mods/patch_catalog.py. Not edited by hand.\n')
        for r in rows:
            f.write('\t'.join(clean(c) for c in r) + '\n')
    print(len(rows), 'patches,', len({r[0] for r in rows}), 'titles')


main()
