# ADR-0121: Grassfield Sans, one typeface for the whole system

Status: Accepted (asked by the owner, Q-176; the licence confirmed by the owner on 2026-12-31, see Decision 6) · Date: 2026-12-30 ·
Decider: owner (the face, its name, "in the system completely, for the next release candidate"); the lead, by delegation, for the way ·
Supersedes: ADR-0069 (Fraunces in the UI module), the family choice of ADR-0003 (Inter for the text) and of ADR-0068 (Q-5, Fraunces for the titles) ·
Related: ADR-0122 (Grassfield Glyphs), ADR-0005 (licences), R-4.6, R-5.3

## Context

Until rc20 the interface was set in two faces that others drew: Inter for the text, Fraunces for the titles and the clock. Both are good; neither is Grassfield's, and
the second one is met on many sites. The owner asked for a typeface of its own, then for one face for the whole system, text included. It was drawn for
Grassfield from an empty page by a program (`branding/type/source/`): no outline comes from another font.

What it has to do that the pair did: small text at 11 to 13 px on a 1x screen, titles at 26 to 44, a clock at 96 whose digits do not move, French complete, bold and
italic, and every character that a session shows in Latin, Greek and Cyrillic.

Ways looked at:

| Way | Why not, or why |
|---|---|
| The new face for the titles only, Inter for the text | The owner asked for one face; two faces with different bones beside each other in one window |
| One variable file a style, 100 to 900 | Qt 6.12 thickens a variable font by itself from weight 700 when the file's default is not a bold (`QFontEngineFT`): the real bold came out bolder than drawn. Seen on captures |
| Static files, one a weight and size | 9 weights × several optical sizes: more files than one can keep right |
| **Two variable files a style: 100 to 699, and 700 to 900 with a bold default** | Every weight is the drawn one; the optical size is an axis in both |

## Decision

1. **Grassfield Sans sets everything the shell and its apps draw**: text, titles, clock (`typography.family`). The titles keep their own roles, sizes and weight (R-5.3.5); what sets them
   apart is the optical size, not another family. **Inter stays a dependency**, for a character Grassfield Sans does not have (`typography.fallbackFamily`).
2. **The optical size follows the size** (`Appearance.axes(px)`, the `opsz` axis from 9 to 72): small text is wider, looser and sturdier, large text tighter and finer. The text steps (11 to 17) share
   the files' default, the drawing for 13, which asks for one face in memory; from 20 px a text sets its axes. It replaces Inter's
   dynamic tracking, Inter Display from 20 px and Fraunces' own axes: `typography.displayFamily`, `displayFrom`, `trackingA/B/C`, `headingFamily`, `headingSoft` and `headingWonk` are retired.
3. **Twelve files, in `ui/Grassfield/Ui/fonts/`**: Grassfield Sans (regular, bold, italic, bold italic), its Hebrew and its Arabic (upright), Grassfield Mono (four styles). The package
   installs them in `/usr/share/fonts/grassfield/`, for every program of the computer, and the module there carries none. A development session and the
   tests find the module's files through fontconfig (`scripts/dev/devenv.sh`).
4. **The session's fontconfig puts it first for the generic names** (`packaging/fontconfig/fonts.conf`), followed by its Hebrew, its Arabic and Inter; GTK's default, the compositor's titles and the boot
   prompt name it. **`monospace` does not change**: it is the person's choice. Grassfield Mono is installed, and can be chosen in Settings.
5. **What memory asks**: Qt copies a font's kerning tables for every size and weight in use. The drawn tables weighed 880 KB; `branding/type/source/kerning.py` rewrites them at about 200 KB
   (at most 18 thousandths of an em from the drawn value, 2 on average, over the pairs that some language writes). Two flat signs in a row (`--`, `==`, `=-`, `>>`)
   keep the drawn value: they stand apart by 1.45 times the room between two stems, so that `--force` in a password prompt does not read as a dash (security review of 2026-12-31).
6. **Licence**: SIL OFL 1.1, no Reserved Font Name, "Copyright 2026 The Grassfield contributors". It is the licence of the faces it replaces and the usual one for a font that documents
   embed. **Confirmed by the owner on 2026-12-31**, knowing that a licence once given with a published copy cannot be taken back for that copy.

## Consequences

- Exception to Q-163 (no new feature before the 1.0), asked by the owner (Q-176).
- Of the three signatures, "Fraunces for the titles" becomes "Grassfield Sans, drawn for it". Gate D1b (what people recognise) is to be run with it.
- The package grows by 8.7 MB, less the 0.4 MB of Fraunces.
- The widths change: over the French words of the interface, a line is 2 % wider than in Inter on average and 7 % at most in nineteen cases of twenty (3 % and 9 % for the strong weight). `menu.maxWidth` goes
  from 400 to 416 for it, and a Quick Settings state that is one pixel too wide ("Automatique") is drawn a step smaller instead of being cut.
- The letters are strokes that cover one another, as in most variable fonts. The files say so (the overlap flags): without them Qt counted the covered edges twice, and "y" looked bold.
- A program that sizes its text in points (GTK) gets the optical size of the points, a third smaller than the pixels: its small text is drawn a little looser than in Grassfield's apps. Accepted.
- The lock screen, the login screen and the password prompt draw it too: through the shared parts of `Grassfield.Ui`. In `shell/security/`,
  comments of the lock's view change, and `SecretSheet.qml` loses an italic (R12: read on 2026-12-31 by a reader other than the author).
- **Not done**: no type designer outside the project and no native reader of Hebrew, Arabic, Greek or Cyrillic has reviewed it. `branding/type/README.md` lists what the automatic checks cover.
