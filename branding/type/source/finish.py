#!/usr/bin/env python3
"""The files that ship, from the variable fonts that the sources write.

  python3 finish.py BUILT OUT      BUILT holds GrassfieldSans-VF.ttf and the others; OUT gets two files per family and style

Two files per family: weights 100 to 699, whose default is Regular, and 700 to the top, whose default is Bold and which says it is
bold. In one file, Qt (6.12, QFontEngineFT) takes a weight of 700 or more for a missing one, because the file's default is not bold,
and thickens the real bold by hand. The optical size stays in both files. The kerning of the Latin files is rewritten small
(kerning.py). The letters are made of strokes that cover one another, and each glyph says so (the overlap flags): without them a
screen counts the covered edges twice, and a letter like y looks bolder than its neighbours. The names, the version and the licence
are written here."""
import os
import sys
from multiprocessing import Pool

from fontTools.otlLib.builder import buildStatTable
from fontTools.ttLib import TTFont
from fontTools.varLib.instancer import instantiateVariableFont, setMacOverlapFlags

import kerning

VERSION = "0.803"
COPYRIGHT = "Copyright 2026 The Grassfield contributors (https://github.com/grassfieldhq/grassfield)"
LICENCE = ("This Font Software is licensed under the SIL Open Font License, Version 1.1. This license is available with a FAQ at: "
           "https://openfontlicense.org")
LICENCE_URL = "https://openfontlicense.org"
WEIGHTS = {100: "Thin", 200: "ExtraLight", 300: "Light", 400: "Regular", 500: "Medium", 600: "SemiBold", 700: "Bold", 800: "ExtraBold",
           900: "Black"}
FILES = ("GrassfieldSans", "GrassfieldSans-Italic", "GrassfieldSansHebrew", "GrassfieldSansArabic", "GrassfieldMono", "GrassfieldMono-Italic")


def finish(job):
    built, out, stem, bold = job
    font = TTFont(os.path.join(built, stem + "-VF.ttf"))
    italic = stem.endswith("-Italic")
    axes = {a.axisTag: a for a in font["fvar"].axes}
    top = int(axes["wght"].maxValue)
    optical = "opsz" in axes
    font = instantiateVariableFont(font, {"wght": (700, 700, top) if bold else (100, 400, 699)}, inplace=True)
    names = font["name"]
    family = names.getDebugName(1)
    base = stem.removesuffix("-Italic")
    default = 700 if bold else 400
    style = " ".join(filter(None, ("Bold" if bold else "", "Italic" if italic else ""))) or "Regular"
    ps = f"{base}-{style.replace(' ', '')}"
    names.names = [n for n in names.names if n.nameID < 256 and n.nameID in (1,)]
    for i, text in ((0, COPYRIGHT), (2, style), (3, f"{VERSION};GF;{ps}"), (4, f"{family} {style}"), (5, f"Version {VERSION}"), (6, ps),
                    (8, "Grassfield"), (11, "https://github.com/grassfieldhq/grassfield"), (13, LICENCE), (14, LICENCE_URL), (25, ps)):
        names.setName(text, i, 3, 1, 0x409)
    font["head"].fontRevision = float(VERSION)
    font["head"].macStyle = (1 if bold else 0) | (2 if italic else 0)
    os2 = font["OS/2"]
    os2.usWeightClass = default
    os2.fsSelection = (os2.fsSelection & ~0b1100001) | (32 if bold else 0) | (1 if italic else 0) | (64 if style == "Regular" else 0)
    # The named weights, at the text size.
    fvar = font["fvar"]
    fvar.instances = [i for i in fvar.instances if i.coordinates["wght"] in WEIGHTS]
    for i in fvar.instances:
        name = WEIGHTS[int(i.coordinates["wght"])]
        if italic:
            name = "Italic" if name == "Regular" else name + " Italic"
        i.subfamilyNameID = names.addMultilingualName({"en": name}, font, mac=False)
        i.postscriptNameID = 0xFFFF
    for a in fvar.axes:
        a.axisNameID = names.addMultilingualName({"en": {"wght": "Weight", "opsz": "Optical Size"}[a.axisTag]}, font, mac=False)
    here = [w for w in WEIGHTS if w <= top and (w >= 700) == bold]
    stat = [dict(tag="wght", name="Weight", ordering=0, values=[
        dict(value=w, name=WEIGHTS[w], flags=2 if w == 400 else 0, **({"linkedValue": 700} if w == 400 else {})) for w in here])]
    if optical:
        stat.append(dict(tag="opsz", name="Optical Size", ordering=1,
                         values=[dict(value=s, name=str(s)) for s in (9, 13, 24, 44, 72) if s >= axes["opsz"].minValue]))
    stat.append(dict(tag="ital", name="Italic", ordering=2,
                     values=[dict(value=1, name="Italic")] if italic else [dict(value=0, name="Roman", flags=2, linkedValue=1)]))
    buildStatTable(font, stat, elidedFallbackName=2)
    said = []
    if base == "GrassfieldSans":
        kerning.rewrite(font, said.append)
    setMacOverlapFlags(font["glyf"])
    path = os.path.join(out, f"{base}-{style.replace(' ', '')}.ttf")
    font.save(path)
    return "; ".join([f"{path} {os.path.getsize(path)}", *said])


if __name__ == "__main__":
    built, out = sys.argv[1:3]
    os.environ.setdefault("SOURCE_DATE_EPOCH", "1798588800")
    os.makedirs(out, exist_ok=True)
    with Pool(4) as pool:
        for line in pool.imap(finish, [(built, out, s, b) for s in FILES for b in (False, True)]):
            print(line)
