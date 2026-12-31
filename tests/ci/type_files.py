#!/usr/bin/env python3
"""The shipped font files are Grassfield Sans and Grassfield Mono as recorded in branding/type (ADR-0121).

  python3 -I tests/ci/type_files.py             check ui/Grassfield/Ui/fonts, exit 1 on any problem
  python3 -I tests/ci/type_files.py --selftest  check that a file changed in each of the ways below is refused
  python3 -I tests/ci/type_files.py --record    write branding/type/fonts.sha256 for the files as they are (after a build)

Read with the standard library alone, from the tables of each file:
- the folder holds the twelve files and the licence text, and each is the one that branding/type/fonts.sha256 records: a letter
  is changed in the sources, never in the file (that a file comes from the sources, only a build tells: branding/type/README.md);
- its family, style and version, one version for all; the weights of its half of the family (a file up to 699 and one from
  700, since Qt draws a false bold over a variable file asked for 700 or more) and the optical sizes 9 to 72;
- nothing but the tables that such a file needs, one after the other to its end: no program for the glyphs (hinting) but the fixed
  `prep` that sets the dropout, no composite glyph, no bitmap, colour or SVG table;
- the overlap flags: its letters are strokes that cover one another, and a renderer that is not told draws the covered edges twice;
- its copyright and licence (OFL-1.1, no reserved name), free embedding, the same copyright as OFL.txt;
- what it must draw: French and English for the Latin files, every digit and Latin letter at one width for the Mono, the
  letters of Hebrew and of Arabic for theirs.
"""
import hashlib
import struct
import sys
import unicodedata
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
FONTS = REPO / "ui" / "Grassfield" / "Ui" / "fonts"
RECORD = REPO / "branding" / "type" / "fonts.sha256"
COPYRIGHT = "Copyright 2026 The Grassfield contributors (https://github.com/grassfieldhq/grassfield)"
LATIN = set(map(ord, "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789 .,;:!?…'’‘“”«»()[]{}/\\|-–—_@#&*+=<>%‰€$£°§·•©®™"
                         "ÀÂÄÆÇÉÈÊËÎÏÔÖŒÙÛÜŸàâäæçéèêëîïôöœùûüÿ\u00a0\u202f→←↑↓⇧⌃⌥⏎⌫✓×"))
HEBREW = set(range(0x5D0, 0x5EB))
ARABIC = {c for c in range(0x621, 0x64B) if unicodedata.category(chr(c)) == "Lo"} - set(range(0x63B, 0x640)) | set(range(0x660, 0x66A))
FAMILIES = {
    "GrassfieldSans": ("Grassfield Sans", True, 900, (9, 72), LATIN),
    "GrassfieldSansHebrew": ("Grassfield Sans Hebrew", False, 900, (13, 72), HEBREW),
    "GrassfieldSansArabic": ("Grassfield Sans Arabic", False, 900, (13, 72), ARABIC),
    "GrassfieldMono": ("Grassfield Mono", True, 800, None, LATIN - {0x202F}),
}

TABLES = set("head hhea maxp OS/2 hmtx cmap prep loca glyf name post gasp GDEF GPOS GSUB HVAR MVAR STAT fvar gvar avar".split())
PREP = bytes.fromhex("b801ff85b0048d")  # scan conversion always on, with dropout control: what fonttools writes for a file without hinting


def tables(data):
    count = struct.unpack(">H", data[4:6])[0]
    out = {}
    for i in range(count):
        tag, _, offset, length = struct.unpack(">4sIII", data[12 + 16 * i:28 + 16 * i])
        out[tag.decode("latin-1")] = data[offset:offset + length]
    return out


def names(t):
    """name id -> text, the English Windows records"""
    _, count, strings = struct.unpack(">HHH", t[:6])
    out = {}
    for i in range(count):
        platform, _, language, name, length, offset = struct.unpack(">HHHHHH", t[6 + 12 * i:18 + 12 * i])
        if (platform, language) == (3, 0x409):
            out[name] = t[strings + offset:strings + offset + length].decode("utf-16-be")
    return out


def axes(t):
    """axis -> (least, default, most)"""
    start, _, count, size = struct.unpack(">HHHH", t[4:12])
    out = {}
    for i in range(count):
        tag, *v = struct.unpack(">4siii", t[start + i * size:start + i * size + 16])
        out[tag.decode()] = tuple(x / 65536 for x in v)
    return out


def characters(t):
    """code -> glyph, from the format 12 or 4 subtable"""
    count = struct.unpack(">H", t[2:4])[0]
    subtables = {struct.unpack(">H", t[o:o + 2])[0]: t[o:] for o in (struct.unpack(">HHI", t[4 + 8 * i:12 + 8 * i])[2] for i in range(count))}
    out = {}
    if 12 in subtables:
        s = subtables[12]
        for i in range(struct.unpack(">I", s[12:16])[0]):
            first, last, glyph = struct.unpack(">III", s[16 + 12 * i:28 + 12 * i])
            out.update({c: glyph + c - first for c in range(first, last + 1)})
        return out
    s = subtables[4]
    n = struct.unpack(">H", s[6:8])[0] // 2
    word = lambda o: struct.unpack(">H", s[o:o + 2])[0]
    for i in range(n):
        end, start, delta, offset = word(14 + 2 * i), word(16 + 2 * (n + i)), word(16 + 2 * (2 * n + i)), word(16 + 2 * (3 * n + i))
        for c in range(start, min(end, 0xFFFE) + 1):
            glyph = c if offset == 0 else word(16 + 2 * (3 * n + i) + offset + 2 * (c - start))
            if glyph:
                out[c] = (glyph + delta) & 0xFFFF
    return out


def widths(t):
    """glyph -> advance"""
    count = struct.unpack(">H", t["hhea"][34:36])[0]
    v = struct.unpack(f">{2 * count}H", t["hmtx"][:4 * count])[::2]
    return lambda glyph: v[min(glyph, count - 1)]


def layout(data):
    """what the file holds beside its known tables: a table of another kind, bytes that belong to none"""
    count, out = struct.unpack(">H", data[4:6])[0], []
    entries = sorted((offset, length, tag.decode("latin-1")) for tag, _, offset, length in (struct.unpack(">4sIII", data[12 + 16 * i:28 + 16 * i]) for i in range(count)))
    odd = {tag for *_, tag in entries} - TABLES
    if odd:
        out.append(f"tables that it does not need: {' '.join(sorted(odd))}")
    if len({tag for *_, tag in entries}) != count:
        out.append("the same table twice")
    at = 12 + 16 * count
    for offset, length, tag in entries:
        if offset != at or offset + length > len(data):
            out.append(f"the table {tag} is not after the one before it")
            break
        at = offset + length
        if any(data[at:at + -at % 4]):
            out.append(f"bytes hidden after the table {tag}")
        at += -at % 4
    else:
        if at != len(data):
            out.append(f"{len(data) - at} bytes after its last table")
    return out


def glyphs(t):
    """each drawn glyph: its number of contours and, past its outline's end points, where its instructions start"""
    glyf, count = t["glyf"], struct.unpack(">H", t["maxp"][4:6])[0]
    if struct.unpack(">h", t["head"][50:52])[0]:
        at = struct.unpack(f">{count + 1}I", t["loca"][:4 * count + 4])
    else:
        at = [2 * v for v in struct.unpack(f">{count + 1}H", t["loca"][:2 * count + 2])]
    for start, end in zip(at, at[1:]):
        if start != end:
            contours = struct.unpack(">h", glyf[start:start + 2])[0]
            yield contours, start + 10 + 2 * max(contours, 0)


def outlines(t):
    """what is wrong with the glyphs: composites, instructions, parts that may overlap and do not say so"""
    glyf, composites, programs, bare = t["glyf"], 0, 0, 0
    for contours, code in glyphs(t):
        if contours < 0:
            composites += 1
        elif contours:
            size = struct.unpack(">H", glyf[code:code + 2])[0]
            programs += size > 0
            bare += not size and not glyf[code + 2] & 0x40  # OVERLAP_SIMPLE, on the first point
    return [f"{n} glyphs {what}" for n, what in ((composites, "made of others"), (programs, "with instructions"), (bare, "without the overlap flag")) if n]


def problems(file, data, version):
    base, _, style = file.removesuffix(".ttf").partition("-")
    family, _, most, sizes, needs = FAMILIES[base]
    bold = style.startswith("Bold")
    odd = layout(data)
    if odd:
        return [f"{file}: {what}" for what in odd]
    t = tables(data)
    n, a, c = names(t["name"]), axes(t["fvar"]), characters(t["cmap"])
    out = []

    def check(ok, what):
        if not ok:
            out.append(f"{file}: {what}")

    check((n.get(1), n.get(2)) == (family, {"BoldItalic": "Bold Italic"}.get(style, style)), f"is named {n.get(1)!r} {n.get(2)!r}")
    check(n.get(5) == version, f"is {n.get(5)!r}, the others {version!r}")
    check(n.get(0) == COPYRIGHT, f"copyright {n.get(0)!r}")
    check("SIL Open Font License, Version 1.1" in n.get(13, "") and "Reserved" not in n.get(13, "") and n.get(14) == "https://openfontlicense.org", "does not state OFL-1.1 without a reserved name")
    check(struct.unpack(">H", t["OS/2"][8:10])[0] == 0, "restricts its embedding")
    check(a.get("wght") == ((700, 700, most) if bold else (100, 400, 699)), f"weights {a.get('wght')}")
    check((a["opsz"][0], a["opsz"][2]) == sizes if sizes and "opsz" in a else a.get("opsz") == sizes, f"optical sizes {a.get('opsz')}")
    check(t["prep"] == PREP, f"a program of its own (prep, {len(t['prep'])} bytes)")
    out.extend(f"{file}: {what}" for what in outlines(t))
    missing = sorted(needs - set(c))
    check(not missing, f"does not draw {' '.join(f'U+{m:04X}' for m in missing[:12])}")
    if base == "GrassfieldMono" and not missing:
        width = widths(t)
        check(len({width(c[m]) for m in needs}) == 1, "letters of several widths")
    return out


def selftest():
    """a shipped file, changed in memory in each way that layout() and outlines() are for"""
    file = "GrassfieldSans-Regular.ttf"
    good = (FONTS / file).read_bytes()
    version = names(tables(good)["name"]).get(5)
    count = struct.unpack(">H", good[4:6])[0]
    where = {good[12 + 16 * i:16 + 16 * i].decode("latin-1"): (12 + 16 * i, *struct.unpack(">II", good[20 + 16 * i:28 + 16 * i])) for i in range(count)}

    def put(at, new):
        return good[:at] + new + good[at + len(new):]

    glyf = where["glyf"][1]
    contours, code = next(g for g in glyphs(tables(good)) if g[0] > 0)
    padded = next(offset + length for _, offset, length in where.values() if length % 4)
    cases = {
        "bytes after its last table": good + b"hidden..",
        "a table that no reader asks for": put(where["gasp"][0], b"Zzzz"),
        "the same table twice, which two readers take apart": put(where["gasp"][0], b"prep"),
        "a colour table": put(where["gasp"][0], b"COLR"),
        "a program for the glyphs": put(where["gasp"][0], b"fpgm"),
        "another prep": put(where["prep"][1], b"\xb0"),
        "a byte between two tables": put(padded, b"\x01"),
        "a glyph with instructions": put(glyf + code, b"\x00\x01"),
        "a glyph made of others": put(glyf + code - 10 - 2 * contours, b"\xff\xff"),
        "a glyph without the overlap flag": put(glyf + code + 2, bytes([good[glyf + code + 2] & ~0x40])),
        "a table that runs past the end": put(where["prep"][0] + 12, struct.pack(">I", len(good))),
    }
    bad = [f"the shipped file: {p}" for p in problems(file, good, version)] + [f"not refused: {what}" for what, data in cases.items() if not problems(file, data, version)]
    for line in bad:
        print("FAIL: type_files selftest:", line)
    if not bad:
        print(f"PASS: type_files selftest ({len(cases)} changed files)")
    return 1 if bad else 0


def main():
    if "--selftest" in sys.argv[1:]:
        return selftest()
    want = [f"{b}-{s}.ttf" for b, (_, italic, *_) in FAMILIES.items() for s in ("Regular", "Bold", *(("Italic", "BoldItalic") if italic else ()))]
    data = {f: (FONTS / f).read_bytes() for f in want if (FONTS / f).is_file()}
    record = "".join(f"{hashlib.sha256(data[f]).hexdigest()}  {f}\n" for f in sorted(data))
    if "--record" in sys.argv[1:]:
        RECORD.write_text(record, encoding="utf-8")
    found = [f"{f}: missing" for f in want if f not in data]
    found += [f"{p.name}: not one of Grassfield's files" for p in sorted(FONTS.iterdir()) if p.name not in (*want, "OFL.txt")]
    if data and RECORD.read_text(encoding="utf-8") != record:
        found.append("not the files that branding/type/fonts.sha256 records (branding/type/README.md)")
    if (FONTS / "OFL.txt").read_text(encoding="utf-8").splitlines()[0] != COPYRIGHT:
        found.append("OFL.txt: not the copyright of the files")
    version = names(tables(data[want[0]])["name"]).get(5) if want[0] in data else None
    for f in data:
        found += problems(f, data[f], version)
    for line in found:
        print("FAIL:", line)
    if not found:
        print(f"PASS: type_files ({len(data)} files, {version})")
    return 1 if found else 0


if __name__ == "__main__":
    sys.exit(main())
