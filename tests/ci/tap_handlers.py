#!/usr/bin/env python3
"""A click stays a click however long the button is held (stability audit 2026-12-30, bench).

  python3 -I tests/ci/tap_handlers.py             check shell/, apps/ and ui/Grassfield/, exit 1 on any problem
  python3 -I tests/ci/tap_handlers.py --selftest  the scanner on fixed samples, with negative controls

Qt's TapHandler takes a press of more than 0.8 s for a long press, and then no tap comes. The time runs while the program is busy: on a
loaded computer the release waits behind a slow frame, and an ordinary click on a notice did nothing. So a TapHandler with a tap says
`longPressThreshold`: 0 where a long press means nothing, its own time where it does (the Dock's icons).
"""
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
OPEN = re.compile(r"^(\s*)(?:[\w.]+:\s*)?(?:\w+\.)?TapHandler\s*\{")
TAP = re.compile(r"^\s*on(?:Single|Double)?Tapped\s*:")


def problems(text):
    """The lines (from 1) of the TapHandlers with a tap and no longPressThreshold."""
    lines, found = text.splitlines(), []
    for i, line in enumerate(lines):
        if not (m := OPEN.match(line)):
            continue
        depth, body = 0, []
        for inner in lines[i:]:
            code = re.sub(r'"(?:[^"\\]|\\.)*"|//.*', "", inner)
            if depth == 1:
                body.append(inner)
            depth += code.count("{") - code.count("}")
            if depth <= 0:
                break
        if "Tapped" in line and "longPressThreshold" not in line:
            found.append(i + 1)
        elif any(TAP.match(b) for b in body) and not any("longPressThreshold:" in b for b in body):
            found.append(i + 1)
    return found


def selftest():
    good = "Item {\n    TapHandler {\n        longPressThreshold: 0\n        onTapped: root.open()\n    }\n    TapHandler {\n        onPressedChanged: go()\n    }\n}\n"
    bad = "Item {\n    TapHandler {\n        onTapped: {\n            root.open();\n        }\n    }\n}\n"
    inline = "Item {\n    TapHandler { onTapped: root.open() }\n}\n"
    nested = "Item {\n    TapHandler {\n        onDoubleTapped: x()\n    }\n    Item {\n        property int longPressThreshold: 0\n    }\n}\n"
    ok = problems(good) == [] and problems(bad) == [2] and problems(inline) == [2] and problems(nested) == [2]
    print("tap_handlers selftest:", "PASS" if ok else "FAIL")
    return 0 if ok else 1


def main():
    if sys.argv[1:] == ["--selftest"]:
        return selftest()
    files = subprocess.run(["git", "-C", str(ROOT), "ls-files", "-z", "--", "shell/*.qml", "apps/*.qml", "ui/Grassfield/*.qml"],
                           capture_output=True, text=True, check=True).stdout.split("\0")
    bad = [f"{name}:{n}" for name in files if name for n in problems((ROOT / name).read_text(encoding="utf-8"))]
    for place in bad:
        print(f"{place}: a TapHandler with a tap and no longPressThreshold (0 where a long press means nothing)")
    if not bad:
        print("tap_handlers: ok")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
