#!/usr/bin/env python3
"""Measures the plugin titlebar of one window on a GF-REF capture (tests/compositor/chrome.sh). No third-party modules.

Usage: chrome_measure.py <capture.ppm> <surface x> <surface y> <surface w> <bar height> <close x> <minimize x> <zoom x>
       <bar middle> [fill=<rrggbb>] [radius=<px>] [bar=<rrggbb>] [rim=<px>]
Positions in output pixels (scale 1): the surface box from `hyprctl clients`, the titlebar geometry from
tests/compositor/titlebar_geometry.sh (button centres right of the surface's left edge, bar middle above its top edge; "auto":
found in the picture, for a bar drawn inside the surface whose height only its toolkit knows, printed as capsule_middle).
The corners are found where the fill colour starts: the titlebar's colour by default; without the plugin (bar height 0)
the window's own content colour (fill=). radius= is the window's rounding, for the junction check. bar=: the bar
of the appearance measured (ui/tokens/tokens.json "titlebar"; the dark one below by default). The bar is
measured down to the surface: the plugin draws no line under it. rim=: the device pixels of the dark appearance's inner rim the plugin draws just inside
the frame (FR57): the bar's first rows and the window's side columns; the bar is measured inside it.
Prints key=value lines:
  capsule_left/_right/_top/_bottom   the edges of the capsule that holds the three buttons (pixel edges, output px): what
                          differs from the bar, along the row of its middle and along the gaps between its buttons
  fill, edge              its tone inside (between two buttons) and on its first and last rows (rrggbb)
  <button>_disc           the tone round the symbol (close, minimize, zoom): the fill, or the button's own disc
  <button>_cx <button>_cy centre of the symbol, weighted by how far each pixel is from the disc
  <button>_w <button>_h   the symbol's box
  <button>_ink            the pixel of the symbol furthest from the disc: its ink
  junction_left/_right    (with radius=) pixels of the content's top corner squares that the rounding cuts away (outside
                          the corner curve) and that differ from the content next to them: the curve between bar and
                          content; 0 when the bar and the content join square
  last_row_colour         the colour of the row right above the surface, 40 px left of its right edge (rrggbb)
  bar_rows                rows of bar colour right above the surface there
  bar_bottom_gap          pixels of the bar's last row (30 px from either end) that are not its colour
  rim_rows                rows lighter than the bar above its rows (the rim along the bar's top; up to rim + 2)
  bar_left_gap            pixels of the bar's first column inside the rim (below the corner) that are not bar colour
  rim_left_rows           (with rim=) pixels of the frame's first column there that are lighter than the bar: the rim;
                          rim_left_expected, how many there are
  corner_diag             first pixel of bar colour on the diagonal from the bar's top-left corner (-1: none); the capsule lies
                          across it on the side it is on: only the other corner is measurable
  corner_diag_right       the same from the top-right corner
  radius_estimate         corner radius estimated from the smaller of the two (rounding_power 2.6; about +-2)
  background_ok           1 when the background next to the corner differs from the bar colour (corner measurable)
"""
import sys

BAR = (0x1F, 0x27, 0x22)  # ui/tokens/tokens.json titlebar.backgroundDark (titlebarPalette(Dark).background)
RIM = 0  # device pixels of the dark appearance's inner rim along the frame (option rim=; the plugin's FR57), 0 without it
ROUNDING_POWER = 2.6  # config/hypr/grassfield/looknfeel.lua decoration.rounding_power


def read_ppm(path):
    with open(path, "rb") as f:
        data = f.read()
    fields, i = [], 0
    while len(fields) < 4:
        while data[i:i + 1].isspace():
            i += 1
        if data[i:i + 1] == b"#":
            while data[i:i + 1] != b"\n":
                i += 1
            continue
        j = i
        while not data[j:j + 1].isspace():
            j += 1
        fields.append(data[i:j])
        i = j
    if fields[0] != b"P6" or int(fields[3]) != 255:
        raise SystemExit(f"chrome_measure: {path}: not an 8-bit binary PPM")
    return int(fields[1]), int(fields[2]), data[i + 1:]


class Image:
    def __init__(self, path):
        self.w, self.h, self.px = read_ppm(path)

    def at(self, x, y):
        if not (0 <= x < self.w and 0 <= y < self.h):
            return None
        o = (y * self.w + x) * 3
        return self.px[o], self.px[o + 1], self.px[o + 2]


def close_to(c, ref, tol):
    return c is not None and max(abs(a - b) for a, b in zip(c, ref)) <= tol


def luminance(c):
    return 0.2126 * c[0] + 0.7152 * c[1] + 0.0722 * c[2]


def lighter(c, ref):
    """The pixel is the rim over `ref`: at least 4 levels lighter (white 0.10 over the dark bar adds about 21)."""
    return c is not None and luminance(c) - luminance(ref) >= 4


def mix(under, over, alpha):
    return tuple(u + (o - u) * alpha for u, o in zip(under, over))


def distance(a, b):
    return max(abs(x - y) for x, y in zip(a, b))


def median(colours):
    """The middle colour, channel by channel: one pixel of a symbol or of an anti-aliased edge does not move it."""
    return tuple(sorted(c[i] for c in colours)[len(colours) // 2] for i in range(3))


def find_middle(img, gap, y0):
    """The middle row (a pixel edge) of the capsule in a bar whose height is not known (a GTK header bar): the first run of at
    least 20 rows that differ from the bar, in the column between two buttons, within 64 px of the bar's top; -1 without one."""
    start = None
    for y in range(y0, y0 + 65):
        c = img.at(gap, y)
        inside = c is not None and distance(c, BAR) >= 3
        if inside and start is None:
            start = y
        if not inside and start is not None:
            if y - start >= 20:
                return (start + y) // 2
            start = None
    return -1


def measure_capsule(img, x0, middle, centres):
    """The capsule that holds the three buttons (cahier des charges R-4.1): its box, its two tones and its symbols.

    x0: the bar's left edge; middle: the row its middle lies on (a pixel edge); centres: the three buttons' centres."""
    out = {}
    step = centres[1] - centres[0]
    # Its left and right ends on the rows of its middle, its top and bottom above a gap between two buttons (no symbol there).
    left = right = None
    span = range(int(centres[0]) - 16, int(centres[2]) + 17)
    differs = [img.at(x, int(middle)) is not None and distance(img.at(x, int(middle)), BAR) >= 3 for x in span]
    # What touches either end before any bar is the window's own side and its rim, not the capsule.
    first, last = (0 if False not in differs else differs.index(False)), (len(differs) if False not in differs else len(differs) - differs[::-1].index(False))
    inside = [x for x, d in zip(span[first:last], differs[first:last]) if d]
    if inside:
        left, right = inside[0], inside[-1] + 1
    # In each of the two gaps, the first and the last row that differ from the bar (inside, a window that is not active shows the
    # bar itself), within two pixels of where they belong: the window's own edge, further up, is not the capsule's. The shorter
    # of the two counts: the image of a pointer on a button hangs across the gap at its right.
    top, bottom = -1, 10 ** 6
    for gap in (int((centres[0] + centres[1]) / 2), int((centres[1] + centres[2]) / 2)):
        rows = [y for y in range(int(middle) - 15, int(middle) + 15) if img.at(gap, y) and distance(img.at(gap, y), BAR) >= 3]
        top, bottom = max(top, min(rows, default=int(middle))), min(bottom, max(rows, default=int(middle) - 1) + 1)
    out["capsule_left"] = -1 if left is None else left
    out["capsule_right"] = -1 if right is None else right
    out["capsule_top"], out["capsule_bottom"] = top, bottom
    # The fill, between the buttons' squares and at their corners; the outline, on the first and the last row of the capsule.
    fill = median([img.at(int(c) + dx, int(middle) + dy) for c in (centres[0], centres[1]) for dx in (int(step / 2),) for dy in (-6, -3, 0, 3, 6)])
    edge = median([img.at(int(centres[1]) + dx, y) for dx in (-6, -3, 0, 3, 6) for y in ((top, bottom - 1) if bottom > top else (int(middle),))])
    out["fill"], out["edge"] = "%02x%02x%02x" % tuple(fill), "%02x%02x%02x" % tuple(edge)
    for name, cx in zip(("close", "minimize", "zoom"), centres):
        # The disc of a button: its colour beside the symbol, inside a circle of the button's size.
        disc = median([img.at(int(cx + dx), int(middle + dy)) for dx, dy in ((-8, 0), (8, 0), (0, -8), (0, 8), (-6, -6), (6, 6))])
        out[f"{name}_disc"] = "%02x%02x%02x" % tuple(disc)
        # The symbol: what differs from the disc within the symbol's box, weighted by how far it goes from it.
        weight = sx = sy = best = 0.0
        box = [10 ** 6, 10 ** 6, -1, -1]
        far = disc
        for yy in range(int(middle) - 7, int(middle) + 7):
            for xx in range(int(cx) - 7, int(cx) + 7):
                c = img.at(xx, yy)
                d = distance(c, disc)
                if d > best:
                    best, far = d, c
        for yy in range(int(middle) - 7, int(middle) + 7):
            for xx in range(int(cx) - 7, int(cx) + 7):
                d = distance(img.at(xx, yy), disc)
                if best < 12 or d < 0.25 * best:
                    continue
                weight += d
                sx += d * (xx + 0.5)
                sy += d * (yy + 0.5)
                box = [min(box[0], xx), min(box[1], yy), max(box[2], xx + 1), max(box[3], yy + 1)]
        ok = weight > 0
        out[f"{name}_cx"] = round(sx / weight, 2) if ok else -1
        out[f"{name}_cy"] = round(sy / weight, 2) if ok else -1
        out[f"{name}_w"], out[f"{name}_h"] = (box[2] - box[0], box[3] - box[1]) if ok else (0, 0)
        out[f"{name}_ink"] = "%02x%02x%02x" % tuple(far)
    return out


def junction(img, x0, y0, step_x, radius, reference):
    """Pixels of the radius x radius square at a top corner of the content (corner pixel at x0, y0; step_x +1 for the
    left corner, -1 for the right one) that lie outside the window's corner curve and differ from `reference`. The
    window's side columns where the dark rim runs (rim=) are left out: the rim is drawn there on purpose."""
    count = 0
    limit = radius ** ROUNDING_POWER
    for j in range(radius):
        for i in range(RIM, radius):
            dx, dy = radius - (i + 0.5), radius - (j + 0.5)
            if dx ** ROUNDING_POWER + dy ** ROUNDING_POWER <= limit:
                continue  # inside the curve: the surface itself is drawn there
            c = img.at(x0 + step_x * i, y0 + j)
            if c is not None and not close_to(c, reference, 6):
                count += 1
    return count


def first_fill_on_diagonal(img, x0, y0, step_x, fill, limit=40):
    """First k where the pixel k steps along the diagonal (and the next one) has the fill colour; -1 if none."""
    for k in range(limit):
        a = img.at(x0 + step_x * k, y0 + k)
        b = img.at(x0 + step_x * (k + 1), y0 + k + 1)
        if close_to(a, fill, 10) and close_to(b, fill, 10):
            return k
    return -1


def main():
    if len(sys.argv) < 10:
        raise SystemExit(__doc__)
    img = Image(sys.argv[1])
    sx, sy, sw, bar_h, close_x, min_x, zoom_x = (int(v) for v in sys.argv[2:9])
    global BAR, RIM  # the bar of the appearance measured (option bar=, from the tokens)
    fill, radius = None, 0
    for option in sys.argv[10:]:
        key, _, value = option.partition("=")
        if key in ("fill", "bar"):
            colour = (int(value[0:2], 16), int(value[2:4], 16), int(value[4:6], 16))
            if key == "fill":
                fill = colour
            else:
                BAR = colour
        elif key == "radius":
            radius = int(value)
        elif key == "rim":
            RIM = int(value)
        else:
            raise SystemExit(__doc__)
    if fill is None:
        fill = BAR
    if sys.argv[9] == "auto":
        middle = find_middle(img, sx + (close_x + min_x) // 2, sy)
        print(f"capsule_middle={middle}")
        if middle < 0:
            return
        mid = sy - middle
    else:
        mid = int(sys.argv[9])
    out = measure_capsule(img, sx, sy - mid, [sx + close_x, sx + min_x, sx + zoom_x])

    col = sx + sw - 40
    last = img.at(col, sy - 1)
    out["last_row_colour"] = "%02x%02x%02x" % last if last else "none"
    # The bar is flat, its token colour exactly; the window border right above it (black 0.58 in the dark appearance since
    # ADR-0024's note of 2026-11-03) came within 8 levels of the dark bar over a mauve wallpaper and was counted as a 32nd row.
    rows = 0
    while rows < 200 and close_to(img.at(col, sy - 1 - rows), BAR, 2):
        rows += 1
    out["bar_rows"] = rows
    # The dark appearance's inner rim (rim=, the plugin's FR57): rows lighter than the bar above them, along the bar's top.
    rim_rows = 0
    while rim_rows < RIM + 2 and lighter(img.at(col, sy - 1 - rows - rim_rows), BAR):
        rim_rows += 1
    out["rim_rows"] = rim_rows

    top = sy - bar_h
    out["bar_bottom_gap"] = sum(1 for x in range(sx + 30, sx + sw - 30) if not close_to(img.at(x, sy - 1), BAR, 8))
    out["bar_left_gap"] = sum(1 for y in range(top + 30, sy) if not close_to(img.at(sx + RIM, y), BAR, 8))
    if RIM:
        out["rim_left_rows"] = sum(1 for y in range(top + 30, sy) if lighter(img.at(sx, y), BAR))
        out["rim_left_expected"] = max(0, sy - top - 30)

    k = first_fill_on_diagonal(img, sx, top, 1, fill)
    out["corner_diag"] = k
    out["corner_diag_right"] = first_fill_on_diagonal(img, sx + sw - 1, top, -1, fill)
    # The 45-degree point of a superellipse corner of radius r lies r * (1 - 2^(-1/p)) from both edges (2.8 px for r 12,
    # 6.1 px for r 26), r being Hyprland's drawn corner, int(decoration.rounding x p / 2 x scale): 22 px for rounding 17 at
    # scale 1, 26 px for 20. The first two pixels of pure fill colour start about 1.5 px further in: the anti-aliased inner
    # edge of the window border (1 px, drawn along the same curve) tints the pixels on the curve. Measured on GF-REF
    # (Hyprland 0.56.2, rounding_power 2.6, scale 1): inset 4 for rounding 12, 6 for 20, 8 for 26.
    inset = 1 - 2 ** (-1 / ROUNDING_POWER)
    k = min((v for v in (k, out["corner_diag_right"]) if v >= 0), default=-1)
    out["radius_estimate"] = round((k - 1.5) / inset, 1) if k >= 0 else -1
    bg = img.at(sx - 8, top - 8)
    out["background_ok"] = int(bg is not None and not close_to(bg, fill, 30))

    if radius > 0 and bar_h > 0:
        # The content next to each corner square, on the content's first row just past the square.
        left_ref = img.at(sx + radius + 4, sy + 1)
        right_ref = img.at(sx + sw - 1 - radius - 4, sy + 1)
        out["junction_left"] = junction(img, sx, sy, 1, radius, left_ref) if left_ref else -1
        out["junction_right"] = junction(img, sx + sw - 1, sy, -1, radius, right_ref) if right_ref else -1

    for key, value in out.items():
        print(f"{key}={value}")


if __name__ == "__main__":
    main()
