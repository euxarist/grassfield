# ADR-0005: License of Grassfield code and assets
Status: Accepted by the owner 2026-10-18 (MIT for Grassfield's own code; root LICENSE); art licence CC-BY-SA-4.0 decided 2026-10-27 · Date: 2026-10-17 · Decider: owner · Amended 2026-12-27 by ADR-0109: the logo's licence, the end of the legal review

## Context
Grassfield reuses or links: Omarchy (MIT), Hyprland headers (BSD-3-Clause), Quickshell (LGPL-3.0-only,
unmodified, used as a runtime), Qt (LGPL-3.0/GPL), KDE Frameworks KIO (installed headers: LGPL-2.0-or-later, or "LGPL-2.0-only OR LGPL-3.0-only OR
LicenseRef-KDE-Accepted-LGPL"; Solid: "LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL"). The compositor plugin is
loaded into Hyprland's process. The repository stays private until the M5 legal review.

Observed, not decided: `pacman -Qi omarchy` reports the URL `https://github.com/basecamp/omarchy`, while the
master prompt and the Omarchy-derived file headers name `omacom/omarchy`. The installed package carries no
licence file, so the upstream copyright line is unverified.

## Options
1. **MIT for code** — matches Omarchy; maximal reuse; plugin compatible with BSD-3 Hyprland.
2. GPL-3.0 — copyleft; compatible with everything above, but blocks reuse in MIT Omarchy upstream.
3. MPL-2.0 — file-level copyleft; less common in this ecosystem.

## Decision (accepted)
- Code (shell QML, plugin C++, bridge, apps, scripts, config): **MIT**, `LICENSE` at the root,
  SPDX headers `SPDX-License-Identifier: MIT` in new source files.
- Code adapted from Omarchy keeps its MIT notice and attribution in the file header.
- Grassfield-made art (symbolic icons, cursors, wallpaper; `branding/`): **CC-BY-SA-4.0**, decided by the owner on
  2026-10-27; provenance per file in `branding/LICENSES.md`. The Grassfield logo is excluded: it is the
  owner's mark, which anyone may redistribute unmodified with Grassfield since 2026-12-27 (Q-156, ADR-0109; it was all rights reserved). (Earlier text attributed the art licence to D-9, which concerned the icon pack, not the licence.)
  Fonts: SIL OFL only, shipped unmodified.
- Third-party notices collected in `THIRD_PARTY.md` (Omarchy MIT, Hyprland BSD-3 headers, Quickshell LGPL
  runtime, Qt, KF6).

## Consequences
- LGPL obligations for Qt/Quickshell/KIO are met by dynamic linking and unmodified distribution; GPL source
  obligations apply to the ISO (M6) and are flagged there.
- Not a legal conclusion. The owner's decisions on the legal questions are in ADR-0109.
