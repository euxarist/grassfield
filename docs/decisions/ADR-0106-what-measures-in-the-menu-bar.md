# ADR-0106: What measures in the menu bar is off at first, and costs nothing while it is off

Status: Accepted as built (written on 2026-12-26 with the merge of #125 and #116; the owner may reopen it) · Date: 2026-12-26 ·
Decider: the integrator, on the maintainer's reviews of #125 and #116 · Related: cahier des charges Q-94 (a menu bar too full), Q-125 (the computer's activity),
R-8.4, gate P1, ADR-0038 (Activity), ADR-0045 (desktop widgets) · Number: 0106 (0102 to 0105 belong to requests that were open that day)

## Context

A contributor asked for the processor's load in the menu bar, with a popover for memory, network, disks, the graphics card and the busiest
processes (#125). Decision Q-125 had just given the same need to the desktop's System widget and refused one more item in the bar. The shell already
had a reader of `/proc/stat`, `/proc/meminfo` and `/proc/net/dev` for that widget; the request brought a second one, with its own parsers and its own rule
for which network cards count. Activity reads far more, but only in its own process, while it is open: nothing it reads can serve a bar.

The same contributor asked for the limits of the AI coding subscriptions (#116), which Omarchy's own collectors write in files. Its first form was on by
default, and ran Omarchy's updater, which asks each service for the limits, every fifteen minutes: on a computer with no agent too, and behind the lock.

## Decision

1. **Each of the two is an option, off at first** (`menubar.showSystemStats`, `menubar.showAgentUsage`, Settings › Menu Bar), as the World Clock is.
   Q-125 keeps its default: nobody gets one more item without asking. When the bar is too full they go behind the "…" with the others (Q-94).
2. **One reader of the computer's load in the shell**: `StatsSampler` (`shell/services`), with one set of parsers (`StatsLogic.js`). The bar's item, its popover and the System
   widgets are its three kinds of users; it reads what the users present need, on one rhythm (`stats.sampleMs`). `SystemSampler` stays the widgets' view of it.
3. **Off costs nothing.** No timer, no file read or watched, no program. System Stats stops counting as a user of the reader when it is off, has no
   room, or the session is locked.
4. **For System Stats, a program runs only while the popover is open**: `top`, `df`, and `nvidia-smi` for an NVIDIA card. The card's graph therefore starts empty.
5. **It shows, it does not act.** The popover ends no process: Activity does, one click away.
6. **Agent Usage asks the services only for who has an agent, and never behind the lock.** Omarchy's updater runs while the item is on, the session is
   unlocked, and there is a record or, looked for once, an agent's command. With nothing to show after one run, it is not run again. The switch's
   line in Settings says that each service is asked. Omarchy keeps the agents, their accounts and the records: Grassfield is a view of them.
7. **Its glyph is a gauge**, not a sparkle: the interface uses no sparkle for AI. `gauge` and `gauge-alert` are drawn on the grid (R-4.9.2):
   an open dial and its needle, with no line under it, so that it never reads as the Grassfield mark at the other end of the bar.

## Consequences

- An item of the bar that measures something (these two, and those that come after them) is off at first and follows point 3.
- A new figure about the computer's load goes in `StatsSampler`, not in a reader of its own.
- An AMD or Intel graphics card shows nothing for now.

## Not verified

The idle cost with the item on (`just gate-idle`, gate P1) and the readings of a real NVIDIA card on this version: both need a computer with a
session. Omarchy's `omarchy-agent-usage-update` and `omarchy-agent` were not run with this version. The contributor ran the card's readings on their own computer.
