"""The letters inside a symbol are those of Grassfield Sans (ui/Grassfield/Ui/fonts), at the weight whose stem is the stroke of the symbol."""
import os, functools, numpy as np
from fontTools.ttLib import TTFont
from fontTools.pens.recordingPen import DecomposingRecordingPen
from fontTools.pens.boundsPen import BoundsPen

FONTS = os.path.dirname(os.path.abspath(__file__)) + '/../../ui/Grassfield/Ui/fonts/GrassfieldSans-'


@functools.lru_cache(None)
def font(bold):
    return TTFont(f"{FONTS}{'Bold' if bold else 'Regular'}.ttf")


@functools.lru_cache(None)
def drawn(ch, w):
    """the contours, the bounds and the em of one character at one weight; the family is two files, up to 699 and from 700"""
    f = font(w > 699)
    g, n = f.getGlyphSet(location={'wght': w}), f.getBestCmap()[ord(ch)]
    p, b = DecomposingRecordingPen(g), BoundsPen(g)
    g[n].draw(p)
    g[n].draw(b)
    return p.value, b.bounds, f['head'].unitsPerEm


@functools.lru_cache(None)
def stems():
    """the stem of the letter l at each weight, in em"""
    o = []
    for w in range(100, 901, 100):
        v, _, u = drawn('l', w)
        P = np.array([q for op, a in v for q in a if q is not None], float)
        y = (P[:, 1].min() + P[:, 1].max()) / 2
        X = [a[0] + (b[0] - a[0]) * (y - a[1]) / (b[1] - a[1]) for a, b in zip(P, np.roll(P, -1, 0)) if (a[1] - y) * (b[1] - y) <= 0 and a[1] != b[1]]
        o.append((max(X) - min(X)) / u)
    return o


def raw(ch, w):
    v, b, u = drawn(ch, w)
    C = []
    for op, a in v:
        if op == 'moveTo':
            cur = np.array(a[0], float)
            c = [('M', cur)]
            C.append(c)
        elif op == 'lineTo':
            cur = np.array(a[0], float)
            c.append(('L', cur))
        elif op == 'qCurveTo':
            a = [None if q is None else np.array(q, float) for q in a]
            if a[-1] is None:
                a = a[:-1]
                cur = s = (a[-1] + a[0]) / 2
                c = [('M', s)]
                C.append(c)
                a = a + [s]
            for i in range(len(a) - 1):
                e = a[i + 1] if i == len(a) - 2 else (a[i] + a[i + 1]) / 2
                c.append(('C', cur + (a[i] - cur) * 2 / 3, e + (a[i] - e) * 2 / 3, e))
                cur = e
        elif op == 'curveTo':
            a = [np.array(q, float) for q in a]
            c.append(('C', *a))
            cur = a[-1]
    for c in C:  # a nick: a very short line that the next curve takes back. The stroke end goes straight into the curve
        i = 2
        while i < len(c) - 1:
            p, q, n = c[i - 1][-1], c[i], c[i + 1]
            if q[0] == 'L' and n[0] == 'C' and 0 < np.hypot(*(q[1] - p)) < .03 * u and np.dot(q[1] - p, n[1] - q[1]) < -.5 * np.hypot(*(q[1] - p)) * np.hypot(*(n[1] - q[1])):
                m = c[i + 2] if i + 2 < len(c) and c[i + 2][0] == 'C' and np.hypot(*(n[3] - q[1])) < .03 * u else n  # the hook that follows goes too
                c[i:i + (3 if m is not n else 2)] = [('C', p + (m[3] - p) / 3, m[2], m[3])]
            else:
                i += 1
    return C, b, u


def letter(ch, size, x, y, fac, w):
    """contours of ch, size = grid units for one em, centred on x, standing on y; fac = its stem against the stroke"""
    from eng import area, rev
    weight = round(float(np.interp(w * fac / size, stems(), range(100, 901, 100))), 1)
    C, b, u = raw(ch, weight if weight <= 699 else max(weight, 700))
    z = size / u
    f = lambda p: np.array([x + (p[0] - (b[0] + b[2]) / 2) * z, y - p[1] * z])
    C = [[(o[0], *[f(q) for q in o[1:]]) for o in c] for c in C]
    return [rev(c) for c in C] if max((area(c) for c in C), key=abs) < 0 else C
