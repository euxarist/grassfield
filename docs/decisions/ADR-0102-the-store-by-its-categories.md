# ADR-0102: The Store by its categories

Status: Accepted (the owner asked for the whole work after the mockup of every page) · Date: 2026-12-27 · Decider: owner (the direction);
the lead, by delegation, for the points marked Q-129 to Q-133 in the cahier des charges, section 13, to be confirmed one by one ·
Amends: ADR-0037 (e.10 forms of Discover, SD6 to SD10 pages) · Related: ADR-0068 (the direction), ADR-0069 (Fraunces), ADR-0037 g (the
catalogue)

## Context

Without the Grassfield catalogue, which is the state of every installation today, Discover was one row of twelve apps per category: nine
rows alike, some 108 items by name, no picture, and nothing that says where to go. The Categories page then showed the same nine names
again, as grey tiles, one click further. An app's page gave its source and its licence twice, and its version only at the bottom.

The owner showed a store whose first page is made of large coloured cards and asked whether the Store could take that approach, then for a
mockup of every page, then for the work itself. What is taken is the structure: a few large, named, coloured places to enter by. The
form is Grassfield's: its brand palette, its hills, its headings in Fraunces, its corners, no neon, no gradient, no floating object.

## Decision

1. **Categories are the way in.** The sidebar lists them, under a header, between the catalogue's sections and what is on this computer
   (Updates, Installed). The Categories page and its row go. `--page=categories` opens Discover, which shows them first (Q-129).
2. **Discover** is, in order: the catalogue's own cards when there is a catalogue; the category cards; "Recently Updated"; the
   catalogue's rows, or, without a catalogue, one row, Games.
   - A category card is a solid ground with two hills, its name, its number of apps and three app icons on light plates. One card,
     Graphics, is large and carries a sentence. The nine fill two, three or four columns without a hole.
   - The nine grounds are five colours of the brand kit (Lac, Terre, Forêt, Vert, Ocre) and four new ones of the same land:
     Bilberry `#4F4A7A`, Heather `#7A4668`, Loch `#1F6B6B`, Peat `#5E4A3C`. A colour never says a category alone: its name does.
3. **Which apps stand on a card** is a choice, written in `apps/store/src/discover.cpp`: the catalogue's own entries first, then a short list
   of well-known free applications per category, by AppStream id, then those of the category by name. Only apps the Store really
   offers here and that have an icon; none on two cards. Nothing is counted, measured or sent: the Store knows no popularity (Q-133).
4. **"Recently Updated"** reads the date of the newest release each app's AppStream data gives: six apps, the latest first, none older
   than 120 days, none dated after today, one per group of apps released together (a suite of a hundred apps published the same day
   counts once). When the data gives no such date the section is not shown.
5. **A category's page** opens on its ground: the page title in Fraunces, the sentence, three plates. Then the source filter and the apps.
6. **An app's page** opens on a band of its category's ground, light, behind its name and its button, which is the page's one filled button.
   Four cards follow: source, version, download size, licence; Information no longer repeats them (Q-131).
7. **Updates**: Check Now stands on the title's line; what the system updates is one card with its one button.
8. **The keys**: Ctrl+1, Ctrl+2 and Ctrl+3 open Discover, Updates and Installed. Categories have no key: nine of them would have moved
   with the catalogue (Q-130).
9. **An operation that ended well says so** for a few seconds in one line at the foot of the window ("“Krita” is installed"), as the
   Viewer's "Copied" does. With the window closed, the notification stays the one that says it (Q-132).

## What does not change

Sources, the installation path, the sheets and their words, the queue, search, the settings, the security rules of ADR-0037. No file
of the helper, of polkit or of the packaging changes: no R12 review is due.

## Weighed and left out

- The neon, the gradients and the three-dimensional objects of the reference: another store's form, and D1b asks that Grassfield be
  recognised in five seconds.
- A tint taken from each app's icon on the cards: nine colours that change with the data are no longer a landmark.
- A photograph or an illustration per category: nine pictures to draw and to keep, and a heavier page. The hills are two paths.
- Round arrows on the screenshots, which the mockup drew: the pager's lines stay (Q-53).
- Rows for all nine categories under the cards: the same apps twice on one page.
- Fetching a popularity (Flathub publishes one): a request more to somebody, for an order of names.

## Consequences

- The four new colours pass D1a (ΔE 9 or more from the reference list) and A2 (white text 4.5:1 or more, on the far hill too), in
  `tests/visual/test_contrast_tokens.py`; the near hill is drawn under the text, never behind it, in `tests/unit/tst_storediscover.qml`.
- The list of well-known applications needs a look when one is renamed or leaves the repositories: an id that is not there is skipped, so
  a card never shows a hole, only another app.
- `SaidCapsule` moves from the Viewer to Grassfield.Ui, and the sidebar's section header becomes a shared `SidebarHeader`, which Files
  uses too: both follow `docs/design-system.md` section 12.9.
