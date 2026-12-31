#!/usr/bin/env bash
# One rule for the text a program sends to a security prompt (ADR-0035 9-13): the tables of the bridge (bridges/prompter/src/Text.cpp) and of
# the shell (shell/lib/PlainLine.js: the secret sheets and the authorization sheet) are the same over all of Unicode, and hold every character
# that Unicode calls ignorable. Static (data layer): the ranges are read from the two sources, whose functions must stay one plain condition.
# What the two flatten() do with the tables is in tests/unit/prompter/tst_prompter.cpp and tests/security/tst_prompter.qml.
# Plain shell test: prints PASS/FAIL, exits non-zero on failure.
set -uo pipefail
root=$(git -C "$(dirname "$0")" rev-parse --show-toplevel)
python3 -I - "$root" <<'PY'
import re
import sys
import unicodedata

root = sys.argv[1]
fails = 0


def check(what, ok):
    global fails
    print(("PASS: " if ok else "FAIL: ") + "plain text rule: " + what)
    fails += not ok


def qt_space(c):
    """QChar::isSpace: tab to carriage return, U+0085, U+00A0 and the separators."""
    return 9 <= c <= 13 or c in (0x20, 0x85, 0xA0) or unicodedata.category(chr(c)) in ("Zs", "Zl", "Zp")


# The conditions a condition may call, by their name in either source.
KNOWN = {"QChar_isSpace": qt_space}


def rule(path, name, form):
    """The code points for which the function `name` of `path` answers true: its body is one condition on c."""
    src = open(f"{root}/{path}", encoding="utf-8").read()
    m = re.search(form % name + r"\s*\{\s*return ([^;{}]+);\s*\}", src)
    if not m:
        return None
    text = m.group(1).replace("QChar::", "QChar_").replace("===", "==").replace("!==", "!=").replace("||", " or ").replace("&&", " and ")
    calls = r"\b(?:" + "|".join(KNOWN) + r")\(c\)"
    if re.sub(calls + r"|0x[0-9A-Fa-f]+|\bc\b|\bor\b|\band\b|<=|>=|==|!=|[<>&()\s]", "", text):
        return None
    test = eval(compile("lambda c: " + " ".join(text.split()), name, "eval"), dict(KNOWN))
    points = {c for c in range(0x110000) if not 0xD800 <= c <= 0xDFFF and test(c)}
    KNOWN[name] = points.__contains__
    return points


CPP = r"bool %s\(char32_t c\)"
JS = r"function %s\(c\)"
TEXT, LINE = "bridges/prompter/src/Text.cpp", "shell/lib/PlainLine.js"
sets = {}
for cpp, js in (("removed", "removedCodePoint"), ("blank", "blankCodePoint"), ("unnamed", "privateCodePoint"), ("space", "spaceCodePoint"), ("symbol", "symbolCodePoint"), ("shaped", "shapedCodePoint")):
    a, b = rule(TEXT, cpp, CPP), rule(LINE, js, JS)
    check(f"{cpp} and {js} are one plain condition each", a is not None and b is not None)
    if a is None or b is None:
        continue
    sets[cpp] = a
    odd = sorted(a ^ b)
    check(f"{cpp} and {js} agree" + "".join(f" U+{c:04X}" for c in odd[:8]), not odd)

if len(sets) == 6:
    # Unicode's Default_Ignorable_Code_Point (DerivedCoreProperties.txt, Unicode 16), the annotation marks and the noncharacters.
    ranges = [(0xAD, 0xAD), (0x34F, 0x34F), (0x61C, 0x61C), (0x115F, 0x1160), (0x17B4, 0x17B5), (0x180B, 0x180F), (0x200B, 0x200F), (0x202A, 0x202E),
              (0x2060, 0x206F), (0x3164, 0x3164), (0xFE00, 0xFE0F), (0xFEFF, 0xFEFF), (0xFFA0, 0xFFA0), (0xFFF0, 0xFFFB), (0x1BCA0, 0x1BCA3),
              (0x1D173, 0x1D17A), (0xE0000, 0xE0FFF), (0xFDD0, 0xFDEF)] + [(p * 0x10000 + 0xFFFE, p * 0x10000 + 0xFFFF) for p in range(17)]
    ignorable = {c for a, b in ranges for c in range(a, b + 1)}
    missed = sorted(ignorable - sets["removed"] - sets["blank"])
    check("every ignorable character is removed or a space" + "".join(f" U+{c:04X}" for c in missed[:8]), not missed)
    more = sorted(sets["removed"] - ignorable)
    private = {c for c in range(0x110000) if not 0xD800 <= c <= 0xDFFF and unicodedata.category(chr(c)) == "Co"}
    check("private use, and nothing else, is shown as U+FFFD", sets["unnamed"] == private)
    check("nothing else is removed" + "".join(f" U+{c:04X}" for c in more[:8]), not more)
    check("a character is removed or a space, never both", not sets["removed"] & sets["space"])
    check("no removed or empty character keeps a joiner as a sign", not sets["symbol"] & (sets["removed"] | sets["blank"]))
    check("no joiner stays between Latin, Greek, Cyrillic, Hebrew, Han or Hangul letters",
          not sets["shaped"] & (set(range(0x600)) | set(range(0x10A0, 0x1780)) | set(range(0x1D00, 0x2190)) | set(range(0x2C00, 0xA800)) | set(range(0xAB00, 0x11000))))
sys.exit(1 if fails else 0)
PY
