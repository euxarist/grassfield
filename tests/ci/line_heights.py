#!/usr/bin/env python3
"""A text that wraps takes its role's line height (UI audit of 2026-12-12, T7; docs/design-system.md section 5).

  python3 -I tests/ci/line_heights.py             check shell/, apps/ and ui/Grassfield/, exit 1 on any problem
  python3 -I tests/ci/line_heights.py --selftest  the scanner on fixed samples, with negative controls

The line-height scale (typography.captionLineHeight 14, calloutLineHeight 15, bodyLineHeight 17, titleLineHeight 19 and the
headings' 30, 39 and 51) is the distance between two lines of one size. Qt's default is the font's own line spacing (Inter: 15.7
at 13 px), so a paragraph that wraps without a line height sets its lines closer than the design system's, and differently in
every app: the audit counted 159 such texts. A text-like object (Text, ElidedText, Label, or an instance of a component whose root
is one) whose `wrapMode` is anything but Text.NoWrap must set `lineHeightMode: Text.FixedHeight` and a `lineHeight`. A component
whose root sets a line height itself (Heading: its role's) satisfies the rule for its instances.

A wrapping text that must keep the font's spacing (a texture of tiny text standing for a page, a user's document drawn at its own
size) says so on its wrapMode line: `// line-height-ok: <reason>`. Editors (TextEdit, TextArea, TextInput) have no line height
and are not read.

Exempt paths (R12, ALLOWED): the security process and the lock and login faces change only with the dedicated security review;
their wrapping texts are counted and listed with --list-r12, for that review's pull request.

  python3 -I tests/ci/line_heights.py --list-r12  the wrapping texts of the exempt paths that still lack a line height
"""
import importlib.util
import re
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
ROOTS = ("shell", "apps", "ui/Grassfield")
TEXT_TYPES = {"Text", "ElidedText", "Label"}
MARKER = "line-height-ok:"
ALLOWED = {
    "shell/security/": "R12: the lock screen, the authorization and secret prompts and safe mode change with the security review",
    "ui/Grassfield/Ui/LockMessage.qml": "R12: the lock and login faces' message (the greeter draws it too), with the security review",
}

_spec = importlib.util.spec_from_file_location("qml_scan", REPO / "tests" / "visual" / "qml_scan.py")
qml_scan = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(qml_scan)

WRAP = re.compile(r"(?:^|[;\s])wrapMode\s*:\s*([^;\n]+)")
LINE_HEIGHT = re.compile(r"(?:^|[;\s])lineHeight\s*:\s*([^;\n]+)")
FIXED_MODE = re.compile(r"(?:^|[;\s])lineHeightMode\s*:\s*[^;\n]*Text\.FixedHeight")


def root_object(code):
    objs = qml_scan.parse_objects(code)
    return next((o for o in objs if o.parent is None), None)


def components(files):
    """{name: sets_line_height} for every QML file whose root object is text-like (directly or through another such component)."""
    roots = {}
    for path, src in files.items():
        if path.name[0].isupper():
            root = root_object(qml_scan.strip(src, True))
            if root is not None:
                roots[path.stem] = (root.type.split(".")[-1], bool(LINE_HEIGHT.search(root.own)) and bool(FIXED_MODE.search(root.own)))
    out = {}
    changed = True
    while changed:
        changed = False
        for name, (base, own) in roots.items():
            if name in out:
                continue
            if base in TEXT_TYPES:
                out[name] = own
                changed = True
            elif base in out:
                out[name] = own or out[base]
                changed = True
    return out


def problems_in(src, rel, comps):
    """Every wrapping text-like object of one file without a fixed line height."""
    raw_lines = src.split("\n")
    code = qml_scan.strip(src, True)
    out = []
    for o in qml_scan.parse_objects(code):
        t = o.type.split(".")[-1]
        if t not in TEXT_TYPES and t not in comps:
            continue
        m = WRAP.search(o.own)
        if not m or m.group(1).strip() in ("Text.NoWrap", "TextEdit.NoWrap"):
            continue
        line = code.count("\n", 0, o.start + 1 + m.start(1)) + 1
        if MARKER in raw_lines[line - 1]:
            continue
        has_height = bool(LINE_HEIGHT.search(o.own)) and bool(FIXED_MODE.search(o.own))
        if has_height or (t in comps and comps[t]):
            continue
        out.append(f"{rel}:{line}: a wrapping {t} without its role's line height (lineHeightMode: Text.FixedHeight and "
                   f"lineHeight: Tokens.typography*LineHeight; or `// {MARKER} <reason>`)")
    return out


def allowed(rel):
    return any(rel.startswith(p) for p in ALLOWED)


def scan():
    files = {}
    for root in ROOTS:
        for path in sorted((REPO / root).rglob("*.qml")):
            files[path] = path.read_text(encoding="utf-8")
    comps = components(files)
    found, exempt, wrapping = [], [], 0
    for path, src in files.items():
        rel = str(path.relative_to(REPO))
        (exempt if allowed(rel) else found).extend(problems_in(src, rel, comps))
        wrapping += len(WRAP.findall(qml_scan.strip(src, True)))
    return found, exempt, wrapping, comps


def selftest():
    comps = {"Heading": True, "WidgetLabel": False}
    ok_text = "Text {\n wrapMode: Text.Wrap\n lineHeightMode: Text.FixedHeight\n lineHeight: Tokens.typographyBodyLineHeight\n}\n"
    cases = [
        # (name, source, problems)
        ("wraps with its line height", ok_text, 0),
        ("one line", "Text {\n text: x\n}\n", 0),
        ("no wrap said", "Text {\n wrapMode: Text.NoWrap\n}\n", 0),
        ("wraps without", "Text {\n wrapMode: Text.Wrap\n}\n", 1),
        ("word wrap without", "ElidedText {\n wrapMode: Text.WordWrap\n maximumLineCount: 2\n}\n", 1),
        ("a Label", "Label {\n wrapMode: Text.Wrap\n}\n", 1),
        ("a line height but not fixed", "Text {\n wrapMode: Text.Wrap\n lineHeight: 1.2\n}\n", 1),
        ("fixed mode, no height", "Text {\n wrapMode: Text.Wrap\n lineHeightMode: Text.FixedHeight\n}\n", 1),
        ("a nested one", "Item {\n Text {\n wrapMode: Text.Wrap\n }\n " + ok_text + "}\n", 1),
        ("one-line object", "Text { wrapMode: Text.Wrap; text: x }\n", 1),
        ("a binding", "Text {\n wrapMode: root.wide ? Text.NoWrap : Text.Wrap\n}\n", 1),
        ("a component that sets its own", "Heading {\n wrapMode: Text.Wrap\n}\n", 0),
        ("a component that does not", "WidgetLabel {\n wrapMode: Text.Wrap\n}\n", 1),
        ("marked", "Text {\n wrapMode: Text.Wrap // line-height-ok: a texture standing for a page\n}\n", 0),
        ("in a comment", "Text {\n // wrapMode: Text.Wrap\n}\n", 0),
        ("in a string", "Text {\n text: \"wrapMode: Text.Wrap\"\n}\n", 0),
        ("an editor", "TextEdit {\n wrapMode: TextEdit.Wrap\n}\n", 0),
        ("a child's line height does not count", "Text {\n wrapMode: Text.Wrap\n Item {\n lineHeight: 3\n }\n}\n", 1),
    ]
    failed = [n for n, src, want in cases if len(problems_in(src, "x.qml", comps)) != want]
    files = {Path("Heading.qml"): "ElidedText {\n lineHeightMode: Text.FixedHeight\n lineHeight: Tokens.x\n}\n",
             Path("WidgetLabel.qml"): "Text {\n font.pixelSize: size\n}\n",
             Path("Deeper.qml"): "WidgetLabel {\n}\n",
             Path("Panel.qml"): "Item {\n}\n"}
    found = components(files)
    if found != {"Heading": True, "WidgetLabel": False, "Deeper": False}:
        failed.append(f"components: {found}")
    for n in failed:
        print("FAIL: line_heights selftest:", n)
    if not allowed("shell/security/lock/LockView.qml") or not allowed("ui/Grassfield/Ui/LockMessage.qml") or allowed("shell/menubar/MenuBar.qml"):
        failed.append("allowed paths")
    if failed:
        return 1
    print(f"PASS: line_heights selftest ({len(cases)} samples, components, exempt paths)")
    return 0


def main():
    if "--selftest" in sys.argv[1:]:
        return selftest()
    found, exempt, wrapping, comps = scan()
    if "--list-r12" in sys.argv[1:]:
        for p in exempt:
            print(p)
        return 0
    for p in found:
        print("FAIL:", p)
    if found:
        print(f"line_heights: {len(found)} wrapping text(s) without a line height")
        return 1
    print(f"line_heights: ok ({wrapping} wrapMode settings read; every wrapping text sets its role's line height; "
          f"{len(comps)} text components; {len(exempt)} in R12 paths left for the security review, --list-r12)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
