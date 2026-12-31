# ADR-0006: Gate thresholds
Status: Accepted (owner delegation D-5, 2026-10-23; status before acceptance: Proposed) · Date: 2026-10-17 · Decider: owner

## Context
§10 thresholds are provisional until confirmed with M0 baselines on the reference machine
(a laptop with Intel UHD 630, 1080p60, scale 1).

## Baselines (spike S6, main session, read-only, 2026-10-17)
| Metric | omarchy-shell (pid 7971, `quickshell -n -p /usr/share/omarchy/shell`) | How |
|---|---|---|
| RSS | 458 824 kB (VmHWM 534 456 kB), 37 threads | `/proc/7971/status` |
| CPU, 60 s sample during agent activity | 0.27 % of one core | `/proc/7971/stat` utime+stime delta |
| CPU, lifetime average (6180 s, interactive use) | 0.95 % of one core | `ps -o time,etimes` |

The 60 s sample is not a 10-minute idle run (P1 needs an owner-run idle measurement in L2).

## Decision
| Gate | Threshold (confirmed / changed) |
|---|---|
| P1† | grassfield-shell + menu-bridge idle CPU ≤ omarchy-shell idle baseline + 0.5 pt of one core over 10 min (owner measures both in L2 with the same method) |
| P2 | grassfield-shell RSS ≤ 458 MB + 150 MB = **608 MB** after 10 min with Dock, menu bar, Overview opened once |
| P3† | unchanged (≥ 95 % frames < 16.7 ms, Balanced) — method fixed in M1 (Hyprland `debug.overlay` is visual only; use `wp_presentation` timestamps from a probe client) |
| P4 | unchanged |
| P5† | unchanged (≤ 2 s); **replaced** by the amendment of 2026-12-28 on P5 (from the shell's launch); its budget is set by that of 2026-12-29 |
| C1 | 8 h nested soak with scripted churn; a **1 h shortened soak** is acceptable for M1 exit if the full run is scheduled before M2 exit |
| others | unchanged from §10 |

## Consequences
- P2 is measured in the nested session (L1) since memory does not depend on DRM.
- Thresholds are revisited at each milestone gate with new measurements.

## Amendment 2026-10-23 (GF-017): governance record
Items 1 and 2 restate owner decisions (the maintainers' project log "Owner decisions", D-1 to D-13: the owner's delegation, rule used for
every choice: how macOS does it). Items 3 to 5 are **PROPOSED by the integrator, owner sign-off pending**: none of them is in
D-1 to D-13 (D-5 covers the acceptance of ADRs only), so they are not recorded as decided.

1. **ADR acceptance (D-5, decided).** All ADRs that were Proposed are Accepted on the owner's delegation; line 2 of each file
   says so and keeps the earlier status and every amendment. A later amendment still follows the usual rule: it is
   written at the end of the ADR with its date and decider.
2. **R3 and A1 (D-1 and D-7, decided; restated in docs/master-prompt.md section 10).**
   D-1: menu bar on every display, one Dock that follows the display whose bottom edge the pointer touches, a window
   restored from the Dock returns to the display and frame it was minimized from. D-7: keyboard access to Minimize,
   Zoom and Close through the Window menu for every window; Grassfield's own apps draw their controls; compositor-drawn
   controls of third-party windows are accepted given those equivalents.
3. **`docs/specs/alpha.md` waiver (PROPOSED, owner sign-off pending).** The M2 alpha acceptance list was replaced in
   practice by the per-surface specs in docs/specs/, their nested scenarios and the final audit (docs/audits/final-1.0/).
   Proposal: judge the 1.0 release candidate against those specs and the gate table, with no separate alpha list.
4. **M5 defect threshold, Q-18 (decided by the owner on 2026-10-27).** 0 blocker, 0 high-severity defect in security
   or data loss, and at most 5 other high-severity defects. (Same wording as master-prompt §1.1 and the M5 exit; it
   replaces the earlier proposal of zero open P0 and P1.)
5. **Milestone approvals (PROPOSED, owner sign-off pending).** M0 to M2 (with item 3), then M3 and M4 once the remediation
   programme (docs/audits/final-1.0/15-remediation-plan.md) closes and F1 is signed per surface; M5 and M6 keep the
   owner-only items (L2 gates, R2, R3, C1 7 days, 30-day dogfood, hardware matrix, legal review). No milestone is approved
   until the owner signs it off.

## Amendment 2026-10-23 (GF-040): resource guard of grassfield-shell.service
Measured: idle CPU 0.25 to 0.33 % of one core, RSS 530 MB growing about 6 MB/h (566 MB after 6 h), other real sessions up to
725 MB, one historical runaway of 118 % CPU and 9.5 GB (docs/audits/final-1.0/benchmarks/real-session-samples.md,
08-performance-audit.md PERF-04). The unit sets `MemoryHigh=1536M`, `MemoryMax=3G`, `CPUQuota=150%`: every limit is far
above any healthy figure (P2 stays 608 MB, a measured gate, not a limit) and below the runaway. Revisit when the long
nested slope test exists.

## Amendment 2026-10-24, integrator under owner delegation D-5 (P3 measurement window)
Owner rule: work as macOS does. What P3 judges is the smoothness of the animation itself: when nothing moves the screen is
static and owes no frames, so the sparse frames that arrive once an animation is over (a thumbnail refreshed, a late
repaint of the shell) are not misses. Measured on 2026-10-24 (nested run of part B): the Overview opened with no window was
95.7 % on time during its first 400 ms and 35.6 % after it; counted over a fixed 1.5 s after the request, the after-part
made it fail.

P3 is therefore measured per request over the animation's own window:
- start: the first frame presented after the request (the animation's first frame; the request's own latency, a process
  started by the harness and the shell's reaction, is printed, not judged);
- end: start + the animation's token duration (ui/tokens/tokens.json `motion.*`: Overview `motion.slow`, Launchpad
  `motion.normal`, Dock magnification the timed glide + `motion.fast`) + one refresh period; for the Overview, the plugin's
  end mark of the phase when later (its windows start moving once the chrome holds the keyboard; feature `frame-times`,
  marks `overview-open` / `overview-closed`).
- the tail, from the end to 1.5 s after the request, stays reported as information (its frames and its longest
  interval) and is attributed like the animation (`tests/visual/frame-attribution.py`), so a late stall stays visible; it
  never fails the gate.
Threshold unchanged: at least 95 % of the animation's frames within 1.2 refresh periods. Tools:
`tests/visual/presented-frames.sh`, `tests/visual/animation-windows.py`, `tests/visual/frame-stats.py`.

## Amendment 2026-11-19, integrator under owner delegation D-5 (P3: refresh-relative threshold, the presentation-time probe)
Owner rule: work as macOS does. A Mac with a 120 Hz ProMotion panel is judged against 120 Hz, not 60: an animation that
holds 60 fps there drops every second frame. The P3 line of the Decision table ("≥ 95 % frames < 16.7 ms") fixed the budget
of a 60 Hz output; on a 120, 144 or 240 Hz output a frame of 16 ms is one, two or three missed refreshes, and the old
threshold called it on time. Since 2026-10-23 the method was meant to be "`wp_presentation` timestamps from a probe client",
but the gate tool (`scripts/gates/frame-pacing.sh`) only had the shell's render-thread time, a proxy that could never pass.

Decision (replaces the P3 row of the table; the 2026-10-24 measurement-window amendment stands):
- **Threshold.** At least **95 %** of the frames presented during the animation's window arrive **within 1.2 refresh
  periods** of the previous one, the period being the output's own (the `refresh` of the presentation feedback, else the
  output's current mode): 20.0 ms at 60 Hz, 10.0 ms at 120 Hz, 8.3 ms at 144 Hz, 5.0 ms at 240 Hz. A missed frame shows as
  two periods. Balanced power profile, on the owner's real session (L2, †), the reference machine first and then each
  refresh rate of the hardware matrix. At least 100 frame intervals per surface, or the run is INCONCLUSIVE.
- **Reported with the verdict, not judged:** p50, p95 and p99 of the frame interval, the worst stall (ms and periods),
  the missed-frame count (the vblank counter's delta − 1 when the compositor reports it, else round(interval / period) − 1)
  and the discarded updates.
- **Method.** `tests/tools/presentprobe`: a Wayland client with a 1×1, almost transparent overlay layer surface (alpha
  1/255, empty input region, top-left corner of the output) that commits on every frame callback and records the
  `wp_presentation` feedback of every commit. A client only receives the feedback of its own surfaces; the compositor
  presents every surface of an output in the same frame, so a frame the shell's animation makes it miss is missed by the
  probe too. Because the probe damages its surface every frame, the compositor owes a frame at every refresh during the
  measurement: the window judged is the one of the 2026-10-24 amendment, approximated from the request (request + 250 ms for
  the `qs ipc` process and the shell's reaction + the animation's token duration + 100 ms of settle; the Dock: the sweep +
  `motion.fast`). The plugin's own presentation log (`tests/visual/presented-frames.sh`, feature `frame-times`) stays the
  attribution tool for the nested session.
- **The probe's own lateness is not the compositor's.** The probe records how late it handled each frame callback (against
  the callback's timestamp, the record's median lag as the compositor's convention). A late frame whose callback the probe
  handled more than max(2 ms, half a period) later than usual is left out and counted apart; when that is more than 5 % of
  the frames, the run is INCONCLUSIVE (a loaded machine: run again idle).
- **Verdicts.** Only the owner's real session can PASS (`just gate-frames --real`). The nested session gives "NESTED, NOT
  VERIFIED" or "NESTED FAIL (indicative)": its output is paced by the host compositor. The render-thread proxy
  (`--proxy`) stays as the fallback where the probe cannot run (no `wp_presentation` or layer-shell), never a PASS.

Consequences: the P3 row of docs/testing/gates.md and the gate tool say the same; `scripts/gates/frame_pacing.py` holds the
judge, tested offline on recorded probe runs at 60, 120, 144 and 240 Hz (tests/shell/frame_pacing_probe.sh,
tests/fixtures/frame-pacing/). Open: the owner's first real-session run on the reference machine (and on a high-refresh
display of the hardware matrix) gives the baseline the next milestone gate revisits.

## Amendment 2026-12-28 (the limits that stopped the shell)
**What was seen.** The owner's laptop with rc16 (i5-10400H, 48 GB, on battery, Low Power Mode by choice, the processor at 1.0 GHz): "you click, you
wait", everywhere. Its own counters after 40 minutes: `grassfield-shell.service` stopped 429 times by `CPUQuota=150%`, 38 s in all, and 593 times by
`MemoryHigh=1536M`. The shell's memory was healthy (346 MB of RSS); the rest was disk cache, 1.1 GB after 10 minutes, read by the short
helpers that run in its unit (Search read the whole home folder). The shell draws every surface on one thread (ADR-0060): when its unit is stopped,
the menu bar, the Dock and every menu stop together.

**Decision.** It replaces the limits of the 2026-10-23 amendment.
- **No `CPUQuota=`** on `grassfield-shell.service`. A quota stops a unit for the rest of each 100 ms once it is used, whether other cores are idle or not, and
  its real size falls with the processor's frequency: it weighs most on battery. It never held the runaway it was written for (118 % of a core, under 150 %).
  The compositor is kept by the scheduler: the two units have the same weight.
- **`MemoryHigh=3G`, `MemoryMax=4G`.** The runaway (9.5 GB) is still stopped; what helpers read no longer reaches the ceiling. P2 stays 608 MB, a measured gate.
- **What reads much of the disk leaves the unit**: a scope of its own with half an app's weight and its own ceiling (`AppLaunch.readerScopeArgv`; the second pass of Search and its
  sentences, `docs/specs/search.md`). Their readers run on threads of their own beside the shell's: together they used the quota up. Omarchy gives `session.slice`, where the shell
  runs, five times the weight of the apps' slice: a helper left in the unit would now pass before the browser.
- `grassfield-security.service` keeps `CPUQuota=150%`, `MemoryHigh=1536M` and `MemoryMax=3G`: it runs no such helper, and was stopped once in the same 40 minutes.

**A rule for what follows: smoothness is the same on battery** (owner, 2026-12-28, Q-164). Low Power Mode is the person's choice, and the session must stay smooth with it: nothing of
Grassfield's waits on a quota, starts a process on the click, or draws while nothing moves.

## Amendment 2026-12-28 (P5 counts from the shell's launch)
Decider: owner, 2026-12-14 (OD-1, `docs/release-quality/08-RELEASE-QUALITY-ROADMAP.md`); written here two weeks later. It replaces the P5 row of the Decision
table, and what ADR-0016 § 10, ADR-0040 and ADR-0041 say of "2 s" from uwsm's start line.

**What was seen.** Counted from the login, P5 failed on every measured login (11.65 to 18.05 s against 2 s), and about 5 s of it pass before the shell's process
exists: uwsm, Hyprland, the session's units. No change in Grassfield's shell could reach 2 s from there.

**Decision.**
- **Start: the launch of the shell**, the first start of `grassfield-shell.service` after the login (systemd's "Starting" line, so the unit's own preparation counts).
  A shell that ends and starts again before the session is usable counts from its first launch: the person waited all that time.
- **End: unchanged**, the shell's "grassfield-shell: usable" line (the menu bar and the Dock of every output drew a frame, the wallpaper and the entrance included).
- **Budget: none yet.** The owner sets it once the start-time work is measured, with 3 to 4 s in mind. Until then `scripts/gates/session_start.py` measures and
  gives no verdict (exit 2): P5 is neither passed nor failed, and the public 1.0 waits for it.
- **The total from the login is always printed, with every phase** (login, compositor ready, shell launched, its process, its configuration, the entrance, usable). What is
  started later, or before the shell, is thus not hidden by the new start point.

## Amendment 2026-12-28 (P1, P3 and P5 are measured twice)
Decider: owner, 2026-12-28 (Q-164, and step 3 of `docs/release/1.0-prompt.md`). P3 asked for the Balanced profile alone; P1 and P5 asked for nothing. rc16 was slow on
battery and no gate could say so.

- **Two measurements for P1, P3 and P5**: on mains with the Balanced profile, and on battery in Low Power Mode (the power-saver profile). Any other power gives numbers
  and no verdict: it is neither.
- **Every report says its power**, read by the tool itself (`gate_power`, `scripts/gates/lib.sh`), at the start and at the end where the measurement lasts.
- **The thresholds of this ADR are those of mains.** Those on battery are the owner's to set (proposed in `docs/release/1.0-plan.md`, section 6); until then the tools
  measure on battery and give no verdict.

## Amendment 2026-12-29 (the thresholds on battery, of the start and of a click)
Decider: owner, 2026-12-29 (cahier Q-166), on the proposal of `docs/release/1.0-plan.md`, section 6. It replaces the last point of the amendment above and "Budget:
none yet" in the one on P5.

**What was measured first.** rc18 on the owner's laptop, on battery in Low Power Mode, after a restart (`docs/testing/runs/20261229T110100Z-ten-minutes-rc18-battery-restarted.md`):
2.8 s from the shell's launch to usable (rc16: 17.3 s); 95 % of the openings within 153 ms for Apps and 59 ms for Search. Nothing was measured on mains yet.

| Gate | On mains, Balanced | On battery, Low Power Mode |
|---|---|---|
| P1 | baseline + 0.5 point of one core (unchanged) | **baseline + 1 point**: the same work takes a processor at half the speed about twice the time |
| P3, P3s | 95 % of the frames on time, 99 % for the signature gestures (unchanged) | **the same** (Q-164) |
| P5 | **a median of 4 s**, the top of what OD-1 aimed at | **6 s**, once and a half |
| A click: Apps, and Search | **95 % of the openings within 300 ms**, from the request to the first frame (`docs/specs/apps.md` A10) | **the same** |

- **A click is judged by the ten-minute check** (`scripts/gates/ten-minutes.py`), on every published candidate. An opening that did not show counts as not within 300 ms. A surface
  whose median is more than a fifth (and more than 20 ms) above the previous version's on the same power also fails: a slower candidate is corrected before anything else.
- **Any other power has no verdict**, nor has one that changed on the way.
- **P5 needs the power of the login**, which the journal does not say. `just gate-startup` takes this boot's login to be on the power of the moment it is run, and says so;
  `--power mains` or `--power battery` says it for a saved journal or several boots, which have no verdict without it.
- These are floors for the release, not aims: a change that makes a surface slower inside them is still a regression.

## Amendment 2026-12-30 (P1: nothing is drawn when nothing changes, on a slow computer too)
Applies Q-164. No threshold changes.

**What was measured.** In the test machine (no graphics card, every widget on the desktop, nobody at the keyboard), the compositor took about two cores without end. Qt takes a window whose frame
the compositor has not answered within 100 ms for hidden, and draws it again whole when the answer comes. The shell has several surfaces: each one's frame made the next one's late, so the menu bar and
the widgets drew each other again about 1.4 times a second, with nothing to draw. An app has one surface: Settings at rest does not do it (3 frames in 15 s).

**What changed.** `grassfield-shell.service` gives Qt 2 s (`QT_WAYLAND_FRAME_CALLBACK_TIMEOUT`), and the hidden System Stats of the menu bar no longer follows the figures that a System widget reads.
Then: one frame of the widget for each reading (2 s), none of the menu bar; the compositor below half a core on that machine. A surface that is really hidden stops drawing after 2 s instead of 0.1 s.

**Not measured here**: a computer with a graphics card, where a frame is late only under load; `just gate-idle` on the owner's laptop says it.
