# ADR-0106: One reader of the computer's load; what measures in the menu bar is off at first

Status: Accepted as built (written on 2026-12-26 with the merge of #125; the owner may reopen it) · Date: 2026-12-26 ·
Decider: the integrator, on the maintainer's review of #125 · Related: cahier des charges Q-94 (a menu bar too full), Q-125 (the computer's activity),
R-8.4, gate P1, ADR-0038 (Activity), ADR-0045 (desktop widgets) · Number: 0106 (0102 to 0105 belong to requests that were open that day)

## Context

A contributor asked for the processor's load in the menu bar, with a popover for memory, network, disks, the graphics card and the busiest
processes (#125). Decision Q-125 had just given the same need to the desktop's System widget and refused one more item in the bar. The shell already
had a reader of `/proc/stat`, `/proc/meminfo` and `/proc/net/dev` for that widget; the request brought a second one, with its own parsers and its own rule
for which network cards count. Activity reads far more, but only in its own process, while it is open: nothing it reads can serve a bar.

## Decision

1. **The item is an option, off at first** (`menubar.showSystemStats`, Settings › Menu Bar), as the World Clock is. Q-125 keeps its default: nobody
   gets one more item without asking. When the bar is too full it goes behind the "…" with the others (Q-94).
2. **One reader in the shell**: `StatsSampler` (`shell/services`), with one set of parsers (`StatsLogic.js`). The bar's item, its popover and the System
   widgets are its three kinds of users; it reads what the users present need, on one rhythm (`stats.sampleMs`). `SystemSampler` stays the widgets' view of it.
3. **Off costs nothing.** With no user there is no timer, no open file and no program. The item stops counting as a user when it is off, has no
   room, or the session is locked.
4. **A program runs only while the popover is open**: `top`, `df`, and `nvidia-smi` for an NVIDIA card. The card's graph therefore starts empty.
5. **It shows, it does not act.** The popover ends no process: Activity does, one click away.

## Consequences

- An item of the bar that measures something (this one, and those that come after it) is off at first and follows points 3 and 4.
- A new figure about the computer's load goes in `StatsSampler`, not in a reader of its own.
- An AMD or Intel graphics card shows nothing for now.

## Not verified

The idle cost with the item on (`just gate-idle`, gate P1) and the readings of a real NVIDIA card on this version: both need a computer with a
session. The contributor ran the card's readings on their own computer.
