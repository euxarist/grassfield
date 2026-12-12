#!/usr/bin/env python3
"""An interrupted motion goes on from where it is (ADR-0059 in the shell and the apps; the finish plan of 2026-12-12, J5).

  python3 -I tests/ci/retarget.py             check shell/, apps/ and ui/Grassfield/, exit 1 on any problem
  python3 -I tests/ci/retarget.py --selftest  the scanner on fixed samples, with negative controls

ADR-0059 made the plugin's window motions retargetable: a motion asked for again on its way continues from the state on screen.
In QML the same fault has one precise form: an animation with a fixed `from:` (a NumberAnimation, PropertyAnimation or
ColorAnimation, alone or in a group) jumps to that value whenever it is started again before it ended, or while its reverse
is playing (a panel closed during its way in and opened again, a card shown twice). Without `from:` an animation starts from
the value on screen, as a Behavior does.

So every one-shot animation with a fixed `from:` fails here unless it says, on its own line or the line above it, why a jump
cannot be seen: `// retarget-ok: <reason>` (it only starts from nothing on screen: an item made for it, or hidden until it
starts; its value is set to `from` anyway just before; ...). A looping animation (`loops:` on it or on a group that holds it:
a pulse, a spinner, a sweep) is not an open or close and is not judged. Exempt paths (ALLOWED), each for its reason: the
security process (R12) and the ambient motions of motion_curves.py (a constant blend, not an interface gesture).
"""
import os
import re
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
ROOTS = ("shell", "apps", "ui/Grassfield")
ALLOWED = {
    "shell/security/": "R12: the security process moves only with the security review",
    "shell/saver/": "ambient: the saver's drift and its pictures' crossfade",
    "shell/desktop/WallpaperFader.qml": "ambient: two wallpapers crossfade at a constant blend",
}
ANIM = re.compile(r"\b(NumberAnimation|ColorAnimation|PropertyAnimation|RotationAnimation|SequentialAnimation|ParallelAnimation)\b(\s+on\s+[\w.]+)?\s*\{")
LEAF = ("NumberAnimation", "ColorAnimation", "PropertyAnimation", "RotationAnimation")
FROM = re.compile(r"^\s*from:\s*\S", re.M)
LOOPS = re.compile(r"^\s*loops:\s*\S", re.M)
MARK = re.compile(r"//\s*retarget-ok:\s*\S.{9,}")


def blocks(src):
    """(kind, start, end) of every animation block, its braces matched."""
    out = []
    for m in ANIM.finditer(src):
        i, depth = m.end(), 1
        while depth and i < len(src):
            if src[i] == "{":
                depth += 1
            elif src[i] == "}":
                depth -= 1
            i += 1
        out.append((m.group(1), m.start(), i))
    return out


def own_text(src, start, end, inner):
    """The block's own lines: its text without the blocks nested in it."""
    text, cut = [], start
    for _k, s, e in sorted(inner, key=lambda b: b[1]):
        if s < cut:
            continue
        text.append(src[cut:s])
        cut = e
    text.append(src[cut:end])
    return "".join(text)


def problems_in(src, rel):
    out = []
    bl = blocks(src)
    lines = src.splitlines()
    for kind, start, end in bl:
        if kind not in LEAF:
            continue
        inner = [b for b in bl if b[1] > start and b[2] <= end]
        own = own_text(src, start, end, inner)
        fm = FROM.search(own)
        if not fm or "\n" not in src[start:end]:
            continue
        outer = [b for b in bl if b[1] < start and b[2] >= end]
        if LOOPS.search(own) or any(LOOPS.search(own_text(src, s, e, [b for b in bl if b[1] > s and b[2] <= e])) for _k, s, e in outer):
            continue
        # The `from:` line, and the lines just above the animation and above its outermost group.
        from_line = src.count("\n", 0, start + src[start:end].find(fm.group(0).strip()))
        first = src.count("\n", 0, start)
        heads = [first] + [src.count("\n", 0, s) for _k, s, _e in outer]
        near = [from_line] + [h - 1 for h in heads if h > 0] + heads
        if any(MARK.search(lines[n]) for n in near if 0 <= n < len(lines)):
            continue
        out.append(f"{rel}:{from_line + 1}: an animation that starts from a fixed `from:` jumps when started again on its way "
                   f"(ADR-0059): start from the value on screen, or say why with `// retarget-ok: <reason>`")
    return out


def scan():
    out = []
    for root in ROOTS:
        for dirpath, _dirs, files in os.walk(REPO / root):
            for name in sorted(files):
                if not name.endswith(".qml"):
                    continue
                path = Path(dirpath) / name
                rel = path.relative_to(REPO).as_posix()
                if any(rel.startswith(a) for a in ALLOWED):
                    continue
                out += problems_in(path.read_text(encoding="utf-8", errors="replace"), rel)
    return out


SAMPLES = {
    "from the value on screen": ("NumberAnimation {\n    target: p\n    property: \"opacity\"\n    to: 1\n}\n", 0),
    "a fixed from": ("NumberAnimation {\n    target: p\n    property: \"opacity\"\n    from: 0\n    to: 1\n}\n", 1),
    "a fixed from, marked on its line": ("NumberAnimation {\n    from: 0 // retarget-ok: the item is made for this fade\n    to: 1\n}\n", 0),
    "a fixed from, marked above": ("// retarget-ok: the card is hidden until it starts\nNumberAnimation {\n    from: 0\n    to: 1\n}\n", 0),
    "marked above its group": ("// retarget-ok: the sheet is hidden until it opens\nParallelAnimation {\n    NumberAnimation {\n        from: 0\n"
                               "        to: 1\n    }\n    NumberAnimation {\n        from: 1\n        to: 2\n    }\n}\n", 0),
    "two in a group, unmarked": ("ParallelAnimation {\n    NumberAnimation {\n        from: 0\n        to: 1\n    }\n"
                                 "    NumberAnimation {\n        from: 1\n        to: 2\n    }\n}\n", 2),
    "a loop": ("NumberAnimation {\n    from: 0\n    to: 360\n    loops: Animation.Infinite\n}\n", 0),
    "a loop on the group": ("SequentialAnimation {\n    loops: 3\n    NumberAnimation {\n        from: 0\n        to: 1\n    }\n}\n", 0),
    "a short reason": ("NumberAnimation {\n    from: 0 // retarget-ok: fine\n    to: 1\n}\n", 1),
    "on a property": ("NumberAnimation on opacity {\n    from: 0\n    to: 1\n}\n", 1),
    "a one-line placeholder": ("foo(NumberAnimation { from: 0 })\n", 0),
    "a from of another type (a slider)": ("Slider {\n    from: 0\n    to: 1\n}\n", 0),
}


def selftest():
    fails = []
    for name, (src, want) in SAMPLES.items():
        got = len(problems_in(src, "sample.qml"))
        if got != want:
            fails.append(f"{name}: {got} problems, want {want}")
    if fails:
        print("retarget selftest: FAIL\n  " + "\n  ".join(fails))
        return 1
    print(f"retarget selftest: ok ({len(SAMPLES)} samples)")
    return 0


def main():
    if "--selftest" in sys.argv[1:]:
        return selftest()
    out = scan()
    if out:
        print("retargetable motion (ADR-0059):\n  " + "\n  ".join(out))
        return 1
    print("retargetable motion: ok (no one-shot animation restarts from a fixed value without its reason)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
