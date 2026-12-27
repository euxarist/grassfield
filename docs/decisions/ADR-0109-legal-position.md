# ADR-0109: The legal position before the public 1.0

Status: Accepted by the owner, point by point · Date: 2026-12-27 · Decider: owner (cahier des charges, section 13, Q-152 to Q-160) ·
Amends: ADR-0005 (the logo's licence, the review), ADR-0017 (the icon theme), ADR-0004 (what the notification history keeps) · Closes: gate
D1c · Related: ADR-0033, ADR-0037, ADR-0050 (what the network sees), ADR-0094 (Ask), ADR-0103 (Connect)

## Context

Gate D1c asks for a legal review of the new direction before the public 1.0. On 2026-12-27 the project was gone through for it: the origin
and the licence of the code, the drawings and the packages; the names; what Grassfield sends and keeps; the terms of the services it can
use; the public texts. The work was done with an AI assistant. It is not a lawyer's opinion, and no official trademark register was searched.
Every question was put to the owner with a recommendation; this record says what the owner decided.

## Decisions

1. **Who and how (Q-152).** Grassfield belongs to Chapdel KAMGA, personally, who publishes it. It is free of charge: nothing is sold, no
   paid support, no sponsor. If that changes, the European rules on the security of products (Cyber Resilience Act) are looked at first. The
   website names the publisher without a postal address. Contact: contact@grassfield.site; security: security@grassfield.site.
2. **D1c is closed without a lawyer (Q-155).** The owner takes the remaining questions as they stand. The file prepared for a reviewer
   (`docs/legal/d1c-review-packet.md`) stays, for the day one is consulted.
3. **The icon theme stays whole (Q-154).** `grassfield-icons` keeps MacTahoe and Pebble as they are (ADR-0017). This is an exception, named in
   `CLAUDE.md` section 3, to the rule that nothing here copies an Apple icon: the rule holds for everything the project draws, and this theme is
   a third party's work, shipped as published. The logos of Apple stay removed from it.
4. **The name and the logo (Q-156).** "Grassfield", "Sanaga", "grassland" and the mark "Horizon" are kept, without a search of the registers and
   without a registration. The logo stays the owner's mark, and anyone may redistribute it unmodified with Grassfield; a version changed in
   another way takes another name and another logo (`TRADEMARKS.md`, `packaging/licenses/grassfield-logo.txt`). Before that, "all rights
   reserved" on files inside free packages left mirrors and distributions without a clear right to carry them.
5. **Privacy (Q-153).** A notice in English and French, in the repository, in Settings and on the website (`PRIVACY.md`, `docs/specs/privacy.md`). A
   switch for the album covers that come from the Internet (`privacy.onlineArtwork`). The text of a phone's notifications is no longer
   written to the disk.
6. **The services of others (Q-157).** Ask keeps Claude and Codex, off by default, as Q-140 decided; each company is asked in writing whether
   it agrees, and a no takes its row out. Agent Usage stays as it is, off by default. The pictures of NASA stay, with the shared
   demonstration key.
7. **The password service for KIO (Q-158)** stays as it is. `THIRD_PARTY.md`, section 2, says what it was written from.
8. **What the public texts say (Q-159).** The project is no longer presented as a copy of macOS anywhere it speaks of itself today; older ADRs keep
   their text, since ADR-0068 supersedes them. The share of the AI assistant is said in the README and in the licences sheet. The names of other
   makers belong to them, and the README, About and the website say that Grassfield is not affiliated with them. The owner's login name,
   personal address and computer leave the current files. The history is not rewritten.
9. **Contributions (Q-160)** keep the present rule of `CONTRIBUTING.md`: what is contributed is under the project's licence. No sign-off is asked.
   No position paper is written on age laws, the CRA, the AI Act or patents; no patent search was made. Grassfield asks nobody's age.

The pictures of an earlier direction on the website stay until new ones replace them.

## Weighed and left out

- Removing both icon packs, or only the look-alikes; replacing the logo's licence by CC-BY-SA; taking Codex, Agent Usage or NASA out of 1.0; rewriting the
  KIO service; a search of the registers and a registration; a sign-off on every commit. Each was proposed to the owner, who decided
  otherwise.

## Consequences

- The licence texts of Grassfield's art, of the photographs, of Fraunces and of the logo go with the packages that hold them, and
  `scripts/dev/check-licenses.sh` fails when one is missing.
- `THIRD_PARTY.md` names every file adapted from Omarchy, not only the first four.
- A change that sends or keeps something new updates the privacy notice in the same pull request (`docs/specs/privacy.md`, PV2).
- A phone's notification of an earlier session shows its app and its phone, not its words.
- D1b, the blind test, is not touched by this record and still gates the public 1.0.
