#!/usr/bin/env python3
"""Every symbol is one of Grassfield Glyphs, drawn once, for the three sizes and in two weights (R-4.9.2, ADR-0122).

  python3 -I tests/ci/icon_glyphs.py             check the files that branding/glyphs/names.txt lists, exit 1 on any problem
  python3 -I tests/ci/icon_glyphs.py --selftest  the readers on fixed samples, with negative controls

branding/glyphs/build.py draws the files from branding/glyphs/drawings and needs packages that a checkout does not have. This
reads its result with the standard library alone:
- the directories of names.txt hold the files it lists and no other (the Grassfield mark, in the shared set, is not one of
  them), at 24 px in the directory and at 20 and 16 px in its 20/ and 16/ (the icon theme's directory has one size);
- a file is a filled outline on the 24 grid: black closed paths and nothing else, no stroke, inside the box, so GTK, Qt and the
  shell's shader recolour it alike; a second path, faint, is the rest of a scale (Wi-Fi's missing arcs);
- a file is the recorded one (branding/glyphs/glyphs.sha256): a drawing is changed in the sources, never in the file (build.py --check
  tells whether it comes from them);
- a bold symbol has its regular twin under the same name;
- the window's symbols are the capsule's, lines of 1.75 with round ends (R-4.1), the same file at the three sizes;
- a symbol of TURNED is another one turned about the centre of the grid: the chevron is drawn once;
- a name written in the QML or JavaScript of the shell and the apps, as the `name` of an Icon or as a `glyph`, has its file, in the bold
  set for a bold Icon (`heavy: true`). A name that is computed is not seen here.
"""
import hashlib
import re
import subprocess
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
GLYPHS = "branding/glyphs"
SHARED = "branding/icons/symbolic"
THEME = "branding/icons/theme/scalable/devices"
MARK = {"grassfield-logo", "grassfield-logo-full"}
SIZES = ("", "20/", "16/")
WEIGHTS = ("regular", "bold", "kept")
# (symbol, the symbol it is turned from, clockwise quarter turns)
TURNED = (("chevron-down", "chevron-right", 1),)
FILE = re.compile(r'<svg xmlns="http://www\.w3\.org/2000/svg" viewBox="0 0 24 24"><path fill="#000" d="([^"]+)"/>'
                  r'(?:<path fill="#000" fill-opacity="0\.\d+" d="([^"]+)"/>)?</svg>\n')
KEPT = re.compile(r'<svg xmlns="http://www\.w3\.org/2000/svg" viewBox="0 0 24 24" fill="none" stroke="#000" stroke-width="1\.75" '
                  r'stroke-linecap="round" stroke-linejoin="round">(?:<path d="[^"]+"/>)+</svg>\n?')
NUMBER = r"-?(?:\d+\.?\d*|\.\d+)"
STEP = re.compile(rf"([MLCQZ])((?: ?{NUMBER})*)")
# A name written out: the whole value, or one branch of a choice; not what a value is compared with.
WRITTEN = re.compile(r'(?:^|[?:]\s*)"([a-z][a-z0-9-]*)"\s*(?=$|[:,;})])')
GLYPH = re.compile(r"(?:^|(?<=[{,(\s]))glyph\s*:\s*([^\n;,}]+)", re.M)
# The parts that draw the window's own symbols, from tokens (R-4.1.3).
CAPSULE = "ui/Grassfield/Ui/WindowControls.qml"
TAKES = {"M": 2, "L": 2, "C": 6, "Q": 4, "Z": 0}


def listed(text):
    """names.txt -> [(directory, weight, file)]"""
    out, here = [], None
    for line in text.splitlines():
        line = line.strip()
        if not line or line.startswith("#"):
            continue
        if line.startswith("["):
            here = tuple(line.strip("[]").split())
            if len(here) != 2 or here[1] not in WEIGHTS:
                raise ValueError(f"names.txt: {line} is not [directory weight]")
            continue
        out.append((*here, line.partition(" of ")[0].partition("=")[0].strip()))
    return out


def points(d):
    """The closed contours of a path as [(step, its points)], or None when it holds anything else than M L C Q Z in absolute."""
    contours, end = [], 0
    for m in STEP.finditer(d):
        if m.start() != end:
            return None
        end = m.end()
        values = [float(v) for v in re.findall(NUMBER, m[2])]
        if len(values) != TAKES[m[1]]:
            return None
        if m[1] == "M":
            if contours and contours[-1][-1][0] != "Z":
                return None
            contours.append([])
        elif not contours or contours[-1] and contours[-1][-1][0] == "Z":
            return None
        contours[-1].append((m[1], list(zip(values[::2], values[1::2]))))
    if end != len(d) or not contours or any(c[-1][0] != "Z" for c in contours):
        return None
    return contours


def problems(name, text):
    """Every problem of one drawn symbol."""
    m = FILE.fullmatch(text)
    if not m:
        return [f"{name}: not a filled outline as build.py writes it (black paths on the 24 grid, no stroke, no transform)"]
    out = []
    for d in filter(None, m.groups()):
        contours = points(d)
        if contours is None:
            out.append(f"{name}: a path that is not closed contours of M, L, C, Q and Z")
        elif not all(0 <= v <= 24 for c in contours for _, ps in c for p in ps for v in p):
            out.append(f"{name}: ink outside the 24 grid")
    return out


def outline(text):
    """The end points of the segments of a drawn symbol, as a set: the same for the same outline wherever its contours start."""
    contours = points(FILE.fullmatch(text)[1])
    return [ps[-1] for c in contours for step, ps in c if ps]


def turned_problems(name, text, original_name, original, quarters):
    """`text` is `original` turned about the centre of the grid."""
    def turn(p):
        for _ in range(quarters % 4):
            p = (24 - p[1], p[0])
        return p

    near = lambda a, b: all(min(abs(p[0] - q[0]) + abs(p[1] - q[1]) for q in b) < .05 for p in a)
    a, b = outline(text), [turn(p) for p in outline(original)]
    return [] if near(a, b) and near(b, a) else [f"{name}: not {original_name} turned (one drawing per symbol, R-4.9.2)"]


def asked(text):
    """The symbols that a QML or JavaScript file names: [(line, name, bold)]"""
    out = [(text.count("\n", 0, m.start(1)) + 1, name, False) for m in GLYPH.finditer(text) for name in WRITTEN.findall(m[1].strip())]
    for m in re.finditer(r"\bIcon\s*\{", text):
        depth, end = 1, m.end()
        while depth and end < len(text):
            depth += {"{": 1, "}": -1}.get(text[end], 0)
            end += 1
        body = text[m.end():end - 1]
        name = re.search(r"(?:^|;)\s*name:\s*([^\n;]+)", body, re.M)
        if name:
            line = text.count("\n", 0, m.end() + name.start(1)) + 1
            out += [(line, n, bool(re.search(r"\bheavy:\s*true\b", body))) for n in WRITTEN.findall(name[1].strip())]
    return out


def missing(rows):
    """Every name that the code writes and no file has."""
    bold = {file for _, weight, file in rows if weight == "bold"}
    regular = {file for _, weight, file in rows if weight != "bold"} | MARK
    files = subprocess.run(["git", "-C", str(REPO), "ls-files", "shell", "apps", "ui"], capture_output=True, text=True, check=True).stdout
    out = []
    for path in files.splitlines():
        if path.endswith((".qml", ".js")) and path != CAPSULE and (REPO / path).is_file():
            for line, name, heavy in asked((REPO / path).read_text(encoding="utf-8")):
                if name not in (bold if heavy else regular):
                    out.append(f"{path}:{line}: no {'bold ' if heavy else ''}symbol is called {name} (branding/glyphs/names.txt)")
    return out


def selftest():
    path = "M4 11L20 11L20 13C15 13.5 9 13.5 4 13Z"
    ok = f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24"><path fill="#000" d="{path}"/></svg>\n'
    cases = [
        ("a drawing", ok, True),
        ("with a faint rest", ok.replace("</svg>", f'<path fill="#000" fill-opacity="0.3" d="{path}"/></svg>'), True),
        ("a stroke", ok.replace('fill="#000"', 'fill="none" stroke="#000"'), False),
        ("another colour", ok.replace("#000", "#123456"), False),
        ("another grid", ok.replace("0 0 24 24", "0 0 48 48"), False),
        ("a transform", ok.replace("<path ", '<path transform="scale(2)" '), False),
        ("an open contour", ok.replace("Z", ""), False),
        ("relative steps", ok.replace("L20 13", "l0 2"), False),
        ("an arc", ok.replace("C15 13.5 9 13.5 4 13", "A8 8 0 0 1 4 13"), False),
        ("a step without its values", ok.replace("L20 13", "L20"), False),
        ("outside the box", ok.replace("L20 11", "L25 11"), False),
        ("two symbols in one file", ok + ok, False),
        ("a style sheet", ok.replace("<path", "<style>path{fill:red}</style><path"), False),
    ]
    failed = [n for n, svg, passes in cases if (problems("t", svg) == []) != passes]
    down = ok.replace(path, "M13 4L13 20L11 20C10.5 15 10.5 9 11 4Z")
    for n, svg, quarters, passes in (("turned", down, 1, True), ("not turned", ok, 1, False), ("turned twice", down, 2, False),
                                     ("a longer one", down.replace("L13 20", "L13 21"), 1, False)):
        if (turned_problems("t", svg, "o", ok, quarters) == []) != passes:
            failed.append(n)
    if listed("# c\n[a regular]\nx\ny = z.solid\nw of v\n[b bold]\nx\n") != [("a", "regular", "x"), ("a", "regular", "y"),
                                                                             ("a", "regular", "w"), ("b", "bold", "x")]:
        failed.append("names.txt")
    code = ('Icon {\n    size: 3\n    heavy: true\n    name: a === "b" ? "c" : "d"\n}\n{kind: "k", glyph: "e", x: 1}\n'
            'glyph: f(x)\nIcon { name: root.glyph }\nText { name: "no" }\nIcon { size: 2; name: "g" }\n')
    if sorted(asked(code)) != [(4, "c", True), (4, "d", True), (6, "e", False), (10, "g", False)]:
        failed.append("the names in the code")
    for n in failed:
        print("FAIL: icon_glyphs selftest:", n)
    if not failed:
        print(f"PASS: icon_glyphs selftest ({len(cases)} samples, 4 turned cases)")
    return 1 if failed else 0


def main():
    if "--selftest" in sys.argv[1:]:
        return selftest()
    found, read = [], {}
    rows = listed((REPO / GLYPHS / "names.txt").read_text(encoding="utf-8"))
    record = dict(reversed(line.split("  ", 1)) for line in (REPO / GLYPHS / "glyphs.sha256").read_text(encoding="utf-8").splitlines())
    want = {}
    for directory, weight, file in rows:
        for size in SIZES[:1] if directory == THEME else SIZES:
            path = f"{directory}/{size}{file}.svg"
            if path in want:
                found.append(f"{path}: listed twice in names.txt")
            want[path] = weight
    for directory in dict.fromkeys(d for d, _, _ in rows):
        for p in sorted((REPO / directory).rglob("*")):
            rel = p.relative_to(REPO).as_posix()
            if p.is_file() and rel not in want and not (directory == SHARED and p.parent == REPO / SHARED and p.stem in MARK):
                found.append(f"{rel}: not in branding/glyphs/names.txt (a symbol enters by a line there, then build.py)")
    for path, weight in want.items():
        p = REPO / path
        if not p.is_file():
            found.append(f"{path}: missing (run branding/glyphs/build.py)")
            continue
        text = read[path] = p.read_text(encoding="utf-8")
        if weight == "kept":
            if not KEPT.fullmatch(text):
                found.append(f"{path}: not lines of 1.75 with round ends on the 24 grid (R-4.1)")
        else:
            found += problems(path, text)
        if not (weight == "kept" and p.parent == REPO / SHARED) and record.pop(path, None) != hashlib.sha256(text.encode()).hexdigest():
            found.append(f"{path}: not the file that build.py wrote (change branding/glyphs/drawings, then run it)")
        if weight == "bold" and want.get(f"{SHARED}/{p.name}") != "regular":
            found.append(f"{path}: no regular twin in {SHARED}")
        if weight == "kept" and text != (REPO / SHARED / p.name).read_text(encoding="utf-8"):
            found.append(f"{path}: not {SHARED}/{p.name}")
    found += [f"glyphs.sha256: {p} is not listed in names.txt" for p in record]
    for name, original, quarters in TURNED:
        a, b = (f"{SHARED}/{n}.svg" for n in (name, original))
        if a in read and b in read:
            found += turned_problems(a, read[a], b, read[b], quarters)
    found += missing(rows)
    for line in found:
        print("FAIL:", line)
    if not found:
        print(f"PASS: icon_glyphs ({len(want)} files, {len({(d, f) for d, _, f in rows})} symbols)")
    return 1 if found else 0


if __name__ == "__main__":
    sys.exit(main())
