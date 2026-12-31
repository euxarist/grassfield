# ADR-0122: Grassfield Glyphs, the symbols of the system

Status: Accepted (asked by the owner, Q-177; the licence, that of Grassfield's art, confirmed by the owner on 2026-12-31 with ADR-0121's) · Date: 2026-12-30 ·
Decider: owner (the set, "in the system completely, for the next release candidate"); the lead, by delegation, for the way ·
Supersedes: the drawings of ADR-0003 as amended on 2026-12-02 (stroke 1.75, round caps) · Related: ADR-0121 (Grassfield Sans), ADR-0014 (icon modes), R-4.9.2

## Context

The symbols were line icons drawn one by one since October: a stroke of 1.75 with round caps, one drawing scaled to 16, 20 and 24 px. They were correct and could have been
anyone's: round caps are what most open sets have. At 16 px, one drawing scaled down put most of its strokes between two pixels. The owner asked for a set that belongs to Grassfield as
its typeface does, and it was drawn with it: 372 symbols, of which the interface uses 269.

Ways looked at:

| Way | Why not, or why |
|---|---|
| A symbol font | A colour, a size and an accessible name already come from `Icon`; a font would bring a second way, and a code point for each symbol in every string |
| Strokes in the SVG, as before | The ends open like the stems of Grassfield Sans, and overlapping parts are cut with a gap: neither is a stroke that SVG knows |
| One outline, scaled | What was there: soft at 16 px on a 1x screen |
| **Filled outlines, one drawing for each optical size** | The file is what is seen. Three drawings of the same symbol, each on whole pixels at its size |

## Decision

1. **The drawing.** A grid of 24 units, a line of 1.75 at 24 px, ends that open slightly as Grassfield Sans' stems do, dots in lozenges, a gap where one part passes before another.
   Two weights, as before: regular (400), and bold (600, a line of about 2.27) for the menu bar's status items only.
2. **Three drawings a symbol**: a directory of symbols holds the 24 px one, `20/` and `16/` the two others. `Icon` takes the drawing whose size divides the device pixels it fills, else the
   nearest (`PixelGrid.symbolDrawing`): 16 px at 2x takes the 16 px drawing, twice; 20 px at 1.25 takes the 24 px one. What asks for a file by its path (the icon theme, a program outside
   Grassfield.Ui) gets the 24 px drawing, as before.
3. **The names do not change.** `branding/glyphs/names.txt` says which symbol each file shows, so no screen, plugin or setting is renamed. Symbols that the interface did not have were added for
   the Viewer and Capture (20).
4. **The files are written by `branding/glyphs/build.py`** from one line of text a symbol, and nobody edits them. `tests/ci/icon_glyphs.py` holds that they are the ones the build wrote, that the
   three sizes exist, that they are filled outlines in one colour, and that every name written out in the code (an Icon's `name`, a `glyph`) exists, in the bold set for a bold Icon.
5. **What does not change**: the mark (Q-141), the app icons, the cursors, and the capsule's own symbols (close, reduce, enlarge: R-4.1.3), which are tokens and keep the chrome weight.
6. **Licence**: CC-BY-SA-4.0, that of the rest of Grassfield's art. Confirmed by the owner on 2026-12-31 with the typeface's.

## Consequences

- Exception to Q-163 (no new feature before the 1.0), asked by the owner (Q-177).
- `boot.glyphStroke` is retired: the boot screen's lock is the shared symbol, filled.
- `tests/ci/icon_strokes.py`, which measured strokes, is replaced by `tests/ci/icon_glyphs.py`.
- The menu bar's weak Wi-Fi keeps the whole shape, its missing arcs paler (30 %), instead of showing fewer arcs.
- The capture tool's "pixelate" is still a checkerboard of five squares; it stays on the legal list (`docs/legal/d1c-review-packet.md`).
- **Not taken in, noted for after the 1.0**: the set's motions, its mirrored drawings for right-to-left languages and its letters by language. The interface has no right-to-left language today, and a
  symbol that moves is a new behaviour.
- **Not done**: no designer outside the project has reviewed them, and nobody has been asked what each one means to them. Gate D1b is to be run with them.
