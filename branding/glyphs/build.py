#!/usr/bin/env python3
"""Draws the interface's symbols from drawings/*.txt into the directories that names.txt lists.

  python3 branding/glyphs/build.py            rewrite every file, and glyphs.sha256
  python3 branding/glyphs/build.py --check    exit 1 when a file is not what the drawings give today

Each symbol is drawn for three sizes (24, 20 and 16 px): the straight edges stand on the pixels of that size, so the drawing at 24 is the file of the directory and the
two others are in 20/ and 16/ (Icon.qml takes the one that fits the device pixels). The files are filled outlines on the 24 grid, black, one path. The packages in
requirements.txt are needed; tests/ci/icon_glyphs.py checks the result without them.
"""
import hashlib
import sys
from multiprocessing import Pool
from pathlib import Path

from draw import clean, d, diff, layers, un
from sym import load

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
SIZES = (24, 20, 16)
WEIGHTS = {"regular": 400, "bold": 600}
ONE_SIZE = {"branding/icons/theme/scalable/devices"}  # an icon theme's scalable directory has one file per name
FAINT = .3
SETS = {px: load(px) for px in SIZES}


def names():
    """[(directory, weight, file, symbol, filled form, the whole that is drawn faint behind it or None)]"""
    out, here = [], None
    for line in (HERE / "names.txt").read_text(encoding="utf-8").splitlines():
        line = line.strip()
        if not line or line.startswith("#"):
            continue
        if line.startswith("["):
            here = line[1:-1].split()
            continue
        line, _, whole = (s.strip() for s in line.partition(" of "))
        file, _, symbol = (s.strip() for s in line.partition("="))
        symbol = symbol or file
        out.append((*here, file, symbol.removesuffix(".solid"), symbol.endswith(".solid"), whole or None))
    return out


def draw(job):
    """one symbol in one form, weight and size"""
    symbol, solid, whole, weight, px = job
    ink = lambda n: un([p for _, p in layers(SETS[px][n], WEIGHTS[weight], "fill" if solid else "line")])
    path = ink(symbol)
    faint = f'<path fill="#000" fill-opacity="{FAINT}" d="{d(clean(diff(ink(whole), path), 1))}"/>' if whole else ""
    return f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24"><path fill="#000" d="{d(path)}"/>{faint}</svg>\n'


def main(check):
    listed = names()
    rows = [(d_, w, f, s, solid, o, px) for d_, w, f, s, solid, o in listed if w in WEIGHTS for px in (SIZES[:1] if d_ in ONE_SIZE else SIZES)]
    jobs = sorted({(s, solid, o, w, px) for _, w, _, s, solid, o, px in rows}, key=str)
    with Pool() as pool:
        made = dict(zip(jobs, pool.map(draw, jobs, chunksize=8)))
    files = {}
    for directory, w, f, s, solid, o, px in rows:
        files[f"{directory}/{'' if px == SIZES[0] else str(px) + '/'}{f}.svg"] = made[(s, solid, o, w, px)]
    for directory, w, f, *_ in listed:
        if w == "kept":
            text = (ROOT / directory / f"{f}.svg").read_text(encoding="utf-8")
            files.update({f"{directory}/{px}/{f}.svg": text for px in SIZES[1:]})
    files["branding/glyphs/glyphs.sha256"] = "".join(f"{hashlib.sha256(t.encode()).hexdigest()}  {p}\n" for p, t in sorted(files.items()))
    stale = []
    for path, text in files.items():
        target = ROOT / path
        if target.is_file() and target.read_text(encoding="utf-8") == text:
            continue
        stale.append(path)
        if not check:
            target.parent.mkdir(exist_ok=True)
            target.write_text(text, encoding="utf-8")
    print(f"glyphs: {len(files) - 1} files, {len(jobs)} drawings, {len(stale)} {'stale' if check else 'written'}")
    for path in stale if check else ():
        print("  stale:", path)
    return 1 if check and stale else 0


if __name__ == "__main__":
    sys.exit(main("--check" in sys.argv[1:]))
