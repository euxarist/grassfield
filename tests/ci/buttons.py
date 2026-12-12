#!/usr/bin/env python3
"""One button per role: a push button is Grassfield.Ui's Button, an icon button its ToolButton (UI audit of 2026-12-12, K3;
docs/design-system.md sections 12.7 and 16.1, Components).

  python3 -I tests/ci/buttons.py             check shell/, apps/ and the greeter, exit 1 on any problem
  python3 -I tests/ci/buttons.py --selftest  the scanner on fixed samples, with negative controls

The audit counted about 56 buttons drawn by hand: an Item, a Rectangle or a Text given `Accessible.role: Accessible.Button`
with a hover, a press, a ring and keys of its own. They drift (a disabled state that dims the label only, a 20 px target, a ring
on any focus, a third icon-button size). This check fails on an `Accessible.role` binding that names `Accessible.Button` or
`Accessible.ButtonMenu` outside ui/Grassfield/Ui/, where the shared components draw them once (Button, ToolButton with
`menuButton` for a menu button, the window capsule, a field's clear button).

What is not a push or an icon button but must still be announced as one (a card or a tile that opens a page, a cell of a grid,
a row, the Dock's tiles, the menu bar's items) says so on its line: `// button-ok: <what it is>`. Exempt paths (ALLOWED), each
for its reason: the security process and the login screen (R12: they change only with the security review), and the few files
whose buttons move with another change, named there.
"""
import re
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
ROOTS = ("shell", "apps", "packaging/greetd/ui")
SHARED = "ui/Grassfield/Ui/"
ALLOWED = {
    "shell/security/": "R12: the security process changes only with the security review",
    "packaging/greetd/": "R12: the login screen changes only with the security review",
    "apps/files/qml/GoToFolderPanel.qml": "the field's clear button: it moves with the fields onto TextField (UI audit of 2026-12-12, K5)",
    "apps/files/qml/SearchCapsule.qml": "the field's clear button: it moves with the fields onto SearchField (K5)",
    "apps/files/qml/BrowserWindow.qml": "a tag chip of the Tags field, a token with its close: it moves with the fields (K5)",
    "apps/files/qml/Sidebar.qml": "the Tags heading that opens a menu: it moves with the one sidebar row (K1)",
    "apps/settings/qml/ColorWell.qml": "a colour well that opens its popover: it moves with the popovers (K6)",
    "shell/notifications/NotificationList.qml": "the Feed's card controls take part in its keyboard hand-off between cards that "
                                                "leave (gate, queueResolve, handoff): their move needs a change of the Feed's own",
}
ROLE = re.compile(r"\bAccessible\.role\s*:")
BUTTON = re.compile(r"\bAccessible\.(ButtonMenu|Button)\b")
OK = re.compile(r"//\s*button-ok:\s*\S.{8,}")


def strip_comment(line):
    """The code of a line, without a trailing // comment (a // inside a string is kept)."""
    in_str = None
    for i, c in enumerate(line):
        if in_str:
            if c == in_str and line[i - 1] != "\\":
                in_str = None
        elif c in "\"'`":
            in_str = c
        elif c == "/" and line[i + 1 : i + 2] == "/":
            return line[:i]
    return line


def scan(text):
    """Problems of one file's text: [(line number, message)]."""
    problems = []
    for n, raw in enumerate(text.splitlines(), 1):
        code = strip_comment(raw)
        if not ROLE.search(code):
            continue
        hit = BUTTON.search(code[ROLE.search(code).end():])
        if not hit or OK.search(raw):
            continue
        problems.append((n, "a button drawn by hand (Accessible.%s): use Button, or ToolButton (menuButton for a menu); a card, "
                            "tile, cell or row says `// button-ok: <what it is>` on the line" % hit.group(1)))
    return problems


def allowed(rel):
    return next((why for path, why in ALLOWED.items() if rel == path or (path.endswith("/") and rel.startswith(path))), None)


def files(root):
    for top in ROOTS:
        base = root / top
        if not base.exists():
            continue
        for p in sorted(base.rglob("*.qml")):
            rel = p.relative_to(root).as_posix()
            if p.is_file() and not rel.startswith(SHARED):
                yield rel, p


def run(root):
    bad = 0
    for rel, p in files(root):
        if allowed(rel):
            continue
        for n, msg in scan(p.read_text(encoding="utf-8", errors="replace")):
            print("%s:%d: %s" % (rel, n, msg))
            bad += 1
    return bad


def selftest():
    cases = [
        ("    Accessible.role: Accessible.Button", 1),
        ("    Accessible.role: Accessible.ButtonMenu", 1),
        ("    Accessible.role: stop ? Accessible.Button : Accessible.ProgressBar", 1),
        ("    Accessible.role: root.checkable ? Accessible.CheckBox : Accessible.Button", 1),
        ("    Accessible.role: Accessible.Button  // button-ok: a card that opens an app's page", 0),
        ("    Accessible.role: Accessible.Button  // button-ok: x", 1),
        ("    Accessible.role: Accessible.RadioButton", 0),
        ("    Accessible.role: Accessible.CheckBox", 0),
        ("    // Accessible.role: Accessible.Button in a comment", 0),
        ("    Accessible.name: qsTr(\"Accessible.Button\")", 0),
        ("    readonly property int r: Accessible.Button", 0),
        ("    Accessible.role: Accessible.StaticText // was Accessible.Button", 0),
    ]
    failed = 0
    for text, want in cases:
        got = len(scan(text))
        ok = got == want
        failed += not ok
        print("%s: %d problem(s), want %d: %s" % ("PASS" if ok else "FAIL", got, want, text.strip()[:90]))
    checks = [
        ("shell/security/polkit/AuthDialog.qml", True),
        ("packaging/greetd/ui/Main.qml", True),
        ("apps/files/qml/SearchCapsule.qml", True),
        ("apps/files/qml/ScopeBar.qml", False),
        ("shell/securityx/Thing.qml", False),
    ]
    for rel, want in checks:
        got = allowed(rel) is not None
        ok = got == want
        failed += not ok
        print("%s: %s allowed=%s, want %s" % ("PASS" if ok else "FAIL", rel, got, want))
    for path, why in ALLOWED.items():
        ok = len(why) > 20 and (path.endswith("/") or (REPO / path).exists())
        failed += not ok
        print("%s: allowlist entry %s has a reason and exists" % ("PASS" if ok else "FAIL", path))
    if failed:
        print("buttons selftest: %d case(s) failed" % failed)
        return 1
    print("buttons selftest: ok (%d cases)" % (len(cases) + len(checks) + len(ALLOWED)))
    return 0


def main(argv):
    if "--selftest" in argv:
        return selftest()
    bad = run(REPO)
    if bad:
        print("buttons: %d problem(s): one button per role, Grassfield.Ui's Button and ToolButton (UI audit of 2026-12-12, K3)" % bad)
        return 1
    print("buttons: ok (no button drawn by hand outside Grassfield.Ui; %d paths allowed, each with its reason)" % len(ALLOWED))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
