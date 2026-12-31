"""Rewrites the kerning of a finished font in a tenth of the room.

The drawing program gives a value to nearly every pair of glyphs, and Qt (6.12) keeps one copy of the whole table for each size and
weight in use: 0.9 MB each, in every process. Here a pair keeps its value within a tolerance (closer by CLOSER units at most, looser
by LOOSER; a unit is a thousandth of the size) and only where the pair is written: both letters in the alphabet of one language
(Hyperglot's data), or a letter or a digit beside a punctuation sign. Glyphs that then behave alike share a class; what no class
holds is an exception. The variations of the values come from a small set of shared ones."""
import unicodedata

import numpy as np
from fontTools.otlLib import builder as ot
from fontTools.varLib.builder import buildVarData, buildVarDevTable
from fontTools.varLib.models import supportScalar
from hyperglot.languages import Languages

CLOSER, LOOSER = 5, 14
MISSES = 3  # pairs of one glyph that may leave its class and be written apart
FAR = 9999.0
# Signs with flat sides: two of them in a row read as one longer sign (-- as a dash) when they are as close as letters are.
FLAT = {"hyphen", "endash", "equal", "plus", "less", "greater", "asciitilde"}


def regions(font):
    store = font["GDEF"].table.VarStore
    tags = [a.axisTag for a in font["fvar"].axes]
    out = [{t: (a.StartCoord, a.PeakCoord, a.EndCoord) for t, a in zip(tags, r.VarRegionAxis) if a.PeakCoord}
           for r in store.VarRegionList.Region]
    places = [{}] + [{t: v[1] for t, v in r.items()} for r in out]
    return store, out, np.array([[supportScalar(p, r) for r in out] for p in places])


def kern_lookups(font):
    gpos = font["GPOS"].table
    at = sorted({i for r in gpos.FeatureList.FeatureRecord if r.FeatureTag == "kern" for i in r.Feature.LookupListIndex})
    return [gpos.LookupList.Lookup[i] for i in at]


def matrix(font):
    """The value of every pair at every master, as a shaper reads it: the first subtable that covers the first glyph and the pair."""
    order = font.getGlyphOrder()
    at = {g: i for i, g in enumerate(order)}
    store, regs, scal = regions(font)
    known = {}

    def value(v):
        dev = getattr(v, "XAdvDevice", None) if v is not None else None
        key = (getattr(v, "XAdvance", 0) or 0 if v is not None else 0, (dev.StartSize, dev.EndSize) if dev else None)
        if key not in known:
            d = np.zeros(len(regs))
            if dev and dev.StartSize < len(store.VarData):
                data = store.VarData[dev.StartSize]
                for k, r in enumerate(data.VarRegionIndex):
                    d[r] = data.Item[dev.EndSize][k]
            known[key] = key[0] + scal @ d
        return known[key]

    m = np.zeros((len(order), len(order), len(scal)), np.float32)
    seen = np.zeros(m.shape[:2], bool)
    for lookup in kern_lookups(font):
        for sub in lookup.SubTable:
            sub = getattr(sub, "ExtSubTable", sub)
            if sub.Format == 1:
                for g, pairs in zip(sub.Coverage.glyphs, sub.PairSet):
                    for r in pairs.PairValueRecord:
                        a, b = at[g], at[r.SecondGlyph]
                        if not seen[a, b]:
                            m[a, b], seen[a, b] = value(r.Value1), True
            else:
                col = np.array([sub.ClassDef2.classDefs.get(g, 0) for g in order])
                rows = np.array([[value(c.Value1) for c in r.Class2Record] for r in sub.Class1Record])
                for g in sub.Coverage.glyphs:
                    i, left = at[g], ~seen[at[g]]
                    m[i][left] = rows[sub.ClassDef1.classDefs.get(g, 0)][col][left]
                    seen[i] = True
    return m


def written(font):
    """Which pairs are written, and the script of each glyph (COMMON: signs and digits)."""
    order = font.getGlyphOrder()
    at = {g: i for i, g in enumerate(order)}
    cmap = font.getBestCmap()
    chars = {}
    for u, g in cmap.items():
        chars.setdefault(g, []).append(chr(u))
    of = [chars.get(g) or chars.get(g.split(".")[0]) or [] for g in order]
    script = np.array([next((s for s in ("LATIN", "GREEK", "CYRILLIC") if any(unicodedata.name(c, "").startswith(s) for c in cs)),
                            "COMMON" if cs else "NONE") for cs in of])
    sign = np.array([any(unicodedata.category(c)[0] in "PN" or unicodedata.category(c) in ("Zs", "Sc") for c in cs) for cs in of])
    together = np.zeros((len(order),) * 2, bool)
    for language in Languages().values():
        for o in language.get("orthographies") or []:
            if o.get("script") not in ("Latin", "Greek", "Cyrillic"):
                continue
            letters = {v for c in f"{o.get('base') or ''} {o.get('auxiliary') or ''}".split() for v in (c, c.upper(), c.lower())}
            i = sorted({at[cmap[ord(c)]] for c in letters if len(c) == 1 and ord(c) in cmap})
            together[np.ix_(i, i)] = True
    stem = np.array([at.get(g.split(".")[0], i) if "." in g[1:] else i for i, g in enumerate(order)])
    together = together[np.ix_(stem, stem)]
    letter = together.any(0)
    return together | np.outer(sign, sign | letter) | np.outer(letter, sign), script


def group(lo, hi, order, misses):
    """Rows whose intervals meet in every column share a class; a row may miss `misses` of them."""
    classes, who = [], np.zeros(len(lo), int)
    for i in order:
        best = None
        for c, (l, h) in enumerate(classes):
            nl, nh = np.maximum(l, lo[i]), np.minimum(h, hi[i])
            bad = (nl > nh).any(1)
            if bad.sum() <= misses:
                cost = ((h - l) - (nh - nl))[~bad].clip(0, 99).sum() + bad.sum() * 300
                if best is None or cost < best[0]:
                    best = cost, c, nl, nh, bad
        if best is None:
            classes.append((lo[i].copy(), hi[i].copy()))
            who[i] = len(classes) - 1
        else:
            _, c, nl, nh, bad = best
            nl[bad], nh[bad] = classes[c][0][bad], classes[c][1][bad]
            classes[c] = nl, nh
            who[i] = c
    return np.array([c[0] for c in classes]), np.array([c[1] for c in classes]), who


class Values:
    """Value records whose variations come from a shared set: the first known variation that keeps the value in its interval."""

    def __init__(self, scal, store):
        self.scal, self.inverse = scal, np.linalg.pinv(scal[1:])
        self.deltas, self.effect = [np.zeros(scal.shape[1], int)], np.zeros((1, len(scal)))
        self.outer, self.data = len(store.VarData), buildVarData(list(range(scal.shape[1])), [], optimize=False)
        store.VarData.append(self.data)
        store.VarDataCount = len(store.VarData)

    def record(self, lo, hi):
        """(record, its value at every master) for a value within lo..hi at every master; None where no kerning is right too."""
        slack = np.maximum(0, 3 - (hi - lo) / 2)
        lo, hi = lo - slack, hi + slack
        if (lo <= 0).all() and (hi >= 0).all():
            return None, np.zeros(len(lo))
        low, high = (lo - self.effect).max(1), (hi - self.effect).min(1)
        fit = np.nonzero(np.floor(high) >= np.ceil(low))[0]
        if len(fit):
            k = fit[0]
            v = int(np.clip(round((low[k] + high[k]) / 2), np.ceil(low[k]), np.floor(high[k])))
        else:
            aim = np.where(hi - lo > FAR, 0, (lo + hi) / 2)
            d = np.round(self.inverse @ (aim[1:] - aim[0])).astype(int)
            k, v = len(self.deltas), int(round(aim[0]))
            self.deltas.append(d)
            self.effect = np.vstack([self.effect, self.scal @ d])
            self.data.addItem(list(d))
        return (v, k), v + self.effect[k]


def rewrite(font, say=print):
    order = font.getGlyphOrder()
    m = matrix(font)
    # The flat signs in a row keep the value the drawing program gives, each pair apart: no class, so no other pair, moves for them.
    flat = [i for i, g in enumerate(order) if g.split(".")[0] in FLAT]
    row = m[np.ix_(flat, flat)].copy()
    m[np.ix_(flat, flat)] = 0
    pairs, script = written(font)
    kerned = pairs & (np.abs(m).max(2) > 0)  # a written pair without kerning must stay without
    lo = np.where(pairs[..., None], m - CLOSER, -FAR)
    hi = np.where(pairs[..., None], m + LOOSER, FAR)
    store, regs, scal = regions(font)
    values = Values(scal, store)

    def record(v):
        if v is None:
            return None
        out = ot.buildValue({"XAdvance": v[0]})
        if v[1]:
            out.XAdvDevice = buildVarDevTable((values.outer << 16) + v[1] - 1)
        return out

    subtables, apart, worst, held = [], {}, 0, 0
    for s in ("LATIN", "GREEK", "CYRILLIC", "COMMON"):
        rows = np.nonzero((script == s) & kerned.any(1))[0]
        if not len(rows):
            continue
        cols = np.nonzero(kerned[rows].any(0))[0]
        l, h = lo[np.ix_(rows, cols)], hi[np.ix_(rows, cols)]
        many = pairs[np.ix_(rows, cols)]
        l1, h1, left = group(l, h, np.argsort(-many.sum(1)), MISSES)
        l2, h2, right = group(l1.transpose(1, 0, 2), h1.transpose(1, 0, 2), np.argsort(-many.sum(0)), MISSES)
        l2, h2 = l2.transpose(1, 0, 2), h2.transpose(1, 0, 2)
        cells, got = {}, np.zeros(l2.shape)
        for a in range(l2.shape[0]):
            for b in range(l2.shape[1]):
                v, got[a, b] = values.record(l2[a, b], h2[a, b])
                if v:
                    cells[a, b] = v
        have = got[left][:, right]
        miss = many & ((have < l - 4) | (have > h + 4)).any(2)
        for a, b in zip(*np.nonzero(miss)):
            v, _ = values.record(l[a, b], h[a, b])
            apart[order[rows[a]], order[cols[b]]] = v or (0, 0)
        worst = max(worst, np.abs(np.where(miss | ~many, 0, np.abs(have - m[np.ix_(rows, cols)]).max(2))).max())
        held += len(cells)
        first = [tuple(order[rows[i]] for i in np.nonzero(left == a)[0]) for a in range(l2.shape[0])]
        second = [tuple(order[cols[i]] for i in np.nonzero(right == b)[0]) for b in range(l2.shape[1])]
        subtables.append({(first[a], second[b]): (record(v), None) for (a, b), v in cells.items()})
    for i, a in enumerate(flat):
        for j, b in enumerate(flat):
            apart[order[a], order[b]] = values.record(row[i, j], row[i, j])[0] or (0, 0)
    glyphs = font.getReverseGlyphMap()
    kern = kern_lookups(font)
    kern[0].SubTable = ot.buildPairPosGlyphs({p: (record(v), None) for p, v in apart.items()}, glyphs) + [
        ot.buildPairPosClassesSubtable(t, glyphs) for t in subtables]
    kern[0].LookupType = 2
    kern[0].SubTableCount = len(kern[0].SubTable)
    for other in kern[1:]:
        raise SystemExit("one kerning lookup was expected")
    # The old variations of the kerning go; those of the marks stay.
    gdef, gpos = font["GDEF"].table, font["GPOS"].table
    used = set()
    gdef.collect_device_varidxes(used)
    gpos.collect_device_varidxes(used)
    moved = store.subset_varidxes(used)
    gdef.remap_device_varidxes(moved)
    gpos.remap_device_varidxes(moved)
    say(f"kerning: {int(kerned.sum())} pairs written, {held} class values, {len(apart)} apart, {len(values.deltas) - 1} variations, "
        f"at most {worst:.0f} units away; GPOS {len(font.getTableData('GPOS'))}, GDEF {len(font.getTableData('GDEF'))} bytes")
