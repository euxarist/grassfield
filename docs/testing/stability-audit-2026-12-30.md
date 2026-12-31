# Stability audit, 2026-12-30

The owner's bar: **the session never goes down, whatever the cause**, and what can still make the use of the system a problem is known and
written. This audit looks for every way Grassfield 1.0.0-rc20 can crash, freeze, lose work or leave the person without a way out, and for what
each one costs. Nothing was changed in the product while auditing; the plan is at the end. The owner then asked for the corrections: they
are in "What was corrected", which says what each finding became.

**How.** Two passes.

1. *Reading.* Seven readers, one per area (the compositor extension; the session's life and its supervision; the shell's core; the visible
   surfaces; Files and Settings; the other apps; the bridges and helpers), each looking for crashes, hangs, unbounded growth, lost work and dead
   ends, with the file and the line. The findings ranked highest were read again in the code by someone other than their finder.
2. *Running.* A new bench (`scripts/gates/vm-bench.sh`, `docs/testing/vm-bench.md`): a QEMU machine whose disk is an Omarchy 4.6.3 machine of
   the stable channel (Hyprland 0.57.2, Quickshell 0.3.2, Qt 6.12.1, uwsm, greetd) with this tree's packages installed by pacman, logged in by
   greetd as Omarchy sets it up. The real compositor, the real extension, the real shell and the real login path, crashed, frozen and filled on
   purpose, each run with a capture of the screen and the journal. Nineteen runs, below.

**What the bench is not.** Mesa's software renderer on an emulated processor (no KVM here): every drawing is slow, so no timing in this
document says anything about gates P1 to P5. No battery, lid, second display, sound card, suspend or real graphics driver; Arch's `linux`
kernel, not Omarchy's; Omarchy's installer did not run (the image applies `omarchy-system-login`, `omarchy-apply-lock` and the default
configuration); the sixteen wallpaper photographs were drawn placeholders; `grassfield-keyring`, `grassfield-sanaga` and `grassfield-notes`
(the `[grassfield]` repository) were assumed, not installed. What depends on any of these is under "Not checked".

**Result.** 84 findings: 5 S0, 13 S1, 27 S2, 39 S3. Of the nineteen bench runs, ten passed, seven failed, one came up degraded and one was
the bench's own fault. The seven failures are seven findings the reading had predicted (ST-L01, ST-L02, ST-L04, ST-C02, ST-B01, ST-B02 with
ST-B04, ST-A03); one finding of the reading was lowered by its run (ST-L03). No crash of the compositor, of the extension or of the shell
happened by itself in the session: every crash in this document was provoked.

- **S0**: the session, the desktop or work in progress is lost, or the machine cannot be used, and the person has no way back that the screen
  shows. **S1**: a part of the desktop stops answering, or a daily path freezes, until a restart, a log out or a command typed in a terminal.
  **S2**: it degrades and comes back by itself or with an obvious gesture, or it needs an unusual start. **S3**: hardening.
- "Seen": **B** reproduced on the bench (the run's number), **C+** read in the code by the finder and again by a second reader, **C** read in
  the code by its finder only, **M** shown by a small program outside the product. Confirm a C before you correct it.

| Area | S0 | S1 | S2 | S3 | In one line |
|---|---|---|---|---|---|
| Session and supervision | 2 | 3 | 4 | 5 | every single crash is caught; the gaps are a crash that repeats, a hang before the first sign of life, and two dead ends |
| Shell, core | 0 | 2 | 4 | 10 | bounded and atomic almost everywhere; deaf to a lost event stream, and killed by a full runtime folder |
| Shell, visible surfaces | 0 | 0 | 3 | 4 | every exclusive surface has a way out; a tray menu of hundreds of entries stalls the shell |
| Compositor extension | 1 | 0 | 6 | 5 | unusually defensive; one path on 0.57 keeps pointers the compositor may free |
| Bridges and helpers | 0 | 2 | 5 | 3 | any program of the session can crash or freeze the menu bridge, with one message |
| Files and Settings | 1 | 2 | 3 | 6 | no silent overwrite found; a copy dies with the session, and a dead network folder freezes the window |
| Other apps | 1 | 4 | 2 | 6 | state is written atomically everywhere; pinned clipboard items can be erased by a permission |

## What was corrected

The findings below are written as they were found. This section says what became of each, in the tree that follows the audit (ADR-0124 for the
decisions that cross modules). "Fixed" means a change with a test that fails without it, unless the row says otherwise; what the bench has
shown since is in "The bench, replayed".

| Findings | State |
|---|---|
| ST-L01 | Fixed: after a crash whose report (Hyprland's own) has a frame in the extension, the next session starts without it, once, says so, and turns it on again at a click; after any other crash the next login says it happened. A compositor killed without a report (no memory left) is not told from an ordinary end |
| ST-L02 | Fixed: the compositor itself shows the notice, Super+Shift+Q logs out without the shell (and the compositor says so when an app holds the log out back), and two sessions in a row without either process start the other session |
| ST-L03 | Fixed for the silence: the configuration is verified before the session (5 s at most, never keeps it from starting) and an error is said in Grassfield's words. Hyprland's own bar stays beside it (ADR-0035, decision 3-15). Starting with the last configuration that verified is not done: no such copy is kept |
| ST-L04 | Fixed: 60 s for a first beat (120 s on a loaded machine; 240 s for a process that still works, a slow start), twice as long after each kill, 480 s at most |
| ST-L05 | Fixed: a second ledger ends a slow loop (6 failures in an hour); after a Try Again that did not hold, safe mode offers Omarchy at the next login and says how to write a report |
| ST-L06 | Fixed: a watcher beside the login screen ends one that stopped answering, and greetd starts it again. A compositor that hangs before its first answer is still watched by nobody |
| ST-L08 | Not a defect at the three places named: Quickshell 0.3.2 compiles a `LazyLoader`'s file at the start. The one part that did load late, a widget first shown after the update, is now kept from the start. Pictures and helper programs still come from the new version until the next login |
| ST-L07, ST-C05 | Fixed: the menu bar says "Security is restarting…" with Try Now; the shell tries the unit again, less and less often. The session still reads locked meanwhile |
| ST-L09 | Fixed for the silence: a helper that stopped for good says what no longer works, and starts again at a click. A helper that hangs without stopping is still not seen |
| ST-L11, ST-L13, ST-L14 | Fixed |
| ST-L10 | Fixed: the ledgers and the safe mode state are removed when a session starts |
| ST-L12, ST-C04 | Not changed: both ask for a measure of eight hours or more (gate C1), which the bench cannot give. C1 fails above 10 MB an hour, so the 6 MB an hour of ST-C04 would pass it: the threshold is the owner's to lower |
| ST-C01 | Fixed: an event echo every 30 s; after two that the compositor confirmed and that never came, the shell ends with status 75 and systemd starts it again |
| ST-C02 | Fixed: a folder that is full is told from a hang, nothing is killed for it, and the person is told; the copies of icons moved to the cache folder. The copies of notification pictures (64 MiB at most) are still in the runtime folder |
| ST-C03, ST-C06, ST-C07, ST-C09 to ST-C14, ST-C16 | Fixed |
| ST-C08 | Fixed for the shortcuts and Show Desktop. One of the reads was already beside the interface thread. Four small reads stay: they decide the order of the start, or guard the person's shortcuts file |
| ST-C15 | Not a defect: Quickshell 0.3.2 sends no second request while one is in flight (measured: one request for the two events of a hotplug) |
| ST-V01 to ST-V07 | Fixed. ST-V04: Search takes 1,024 characters |
| ST-P01 to ST-P04, ST-P07, ST-P08, ST-P11, ST-P12 | Fixed |
| ST-P05 | Not a defect: raising a kept window gives it the permission to stay over the zoomed one, so the lower and the raise happen once per zoom, not at each frame (read in Hyprland 0.56.2 and 0.57.2) |
| ST-P06 | Not changed: the narrower damage could leave protected pixels in a capture. Privacy wins over the cost |
| ST-P09 | Not changed: the stamp's first line is Hyprland's own hash, compared as it is by every reader. A stricter stamp would refuse the packaged extension at each patch release of a library |
| ST-P10 | Fixed for the `popen` of the configuration: it runs only for a person whose own build could pass. Not changed in the extension: one `access()` per new window stays, on the program's own folder |
| ST-B01 to ST-B10 | Fixed. ST-B06 and ST-B07 have no test of their own |
| ST-F01 | Fixed: Log Out, Restart and Shut Down ask while Files works, and go on by themselves when it has finished; a short copy also holds the power off for a few seconds. A journal of unfinished copies at the next start would be a new feature (Q-163): not done |
| ST-F02 | Fixed for the reads: each one a person's gesture needs of a folder that is not on a local disk runs on a worker, with a deadline and "This folder is not answering." The writes that follow (a rename in place, permissions, tags) stay on the interface thread, right after a read that answered: a share that dies between the two still holds the window. The bench found four more reads (run 29), corrected too. A folder that holds the mount point of a dead share stays on "Loading…" |
| ST-F03 to ST-F12 | Fixed. ST-F11: the effect described does not happen (Omarchy's own command refuses less than 1 %); Settings now holds the floor itself |
| ST-A01 to ST-A04, ST-A06 to ST-A12 | Fixed. ST-A09: the bench found the Viewer reading the disk on the thread that draws, beyond its end (run 33); corrected too, except for a PDF, an animation or a film already open, which Qt reads itself |
| ST-A05 | By design |
| ST-A13 | Not changed: with the writes on a worker, a copy could reach the disk after the person cleared it (ADR-0034 section 6) |

**The security read of the corrections** (R12, 31 December, on 796538b54). Three readers other than the author, agents and not people, each its part: the
session and the login; the lock, the password prompts and the bridges; the extension, the packages, Files and the clipboard. No blocker. The hash of
`SafeMode.qml` may stand. What they found, and what became of it in the 1.0.0-rc22:

| Found | State |
|---|---|
| A worker of Files that asked for the type of a file on a dead share held Qt's one lock on types, and the windows stopped at their next question (ST-F02, ST-F03) | Corrected: `apps/filetype.h`, `FileOps.AFileThatDoesNotOpenHoldsNoOtherQuestionAboutATypeOnThisThread` (blocked for more than a minute before) |
| An `UnInhibit` sent while no menu bridge ran was lost, and the cookie taken back after the restart kept the idle lock off for as long as the application ran; a bridge ended by its watchdog could take its cookies back (ST-B05) | Corrected: 35 s in place of 60, and a cookie taken back is let go after two hours (`ScreenSaverStore.*`) |
| The clipboard's pinned items came back at the next start when they were cleared in a run that could not write their store | Corrected: a clear that the person asks for is carried out (`DiskStore::deleteAsked`) |
| Log Out over a copy of more than five minutes stopped without a word | Corrected: the notice is shown again (`tests/shell/session_end.sh`) |
| Safe mode still says "Omarchy opens at the next login" after the person chose Grassfield again in Settings, until the security process restarts | Left: it says too much, and does nothing |
| When the system bus comes back, the prompter restarts and closes a password prompt that is open | Left: the program asks again |
| With 16 reads left without an answer, Files says of a healthy folder too that it is not answering; 64 items or more on a slow local disk are refused after 5 s; a second drop while the first is still read takes its place | Left: trying again works, nothing is lost on the disk |
| The login screen's watcher does not look at the load of the computer: four questions of more than 8 s in a row end a login screen that is only slow | Left: greetd starts it again |
| Super+Shift+Q logs out without the question while the shell is starting, and the notices name that key even when the person changed it | Left, with the owner's question on that key (ADR-0124) |
| Closing the windows has no limit of its own time when the compositor hardly answers | Left |
| A clear of the clipboard asked while no helper ran is recorded as done when there was no record yet and the store could not be read at that start (second read, older than the audit) | Left: it takes both at once |
| The two hours of a screen saver cookie start again each time the menu bridge does (second read) | Left: it takes a crash every two hours |

**Found while correcting, and corrected with them.**

- `QSaveFile::commit()` answers "done" after a `write()` that a full disk cut short, for texts above 16 KiB: the cut file then replaced the whole
  one. Every writer of the apps now looks at what `write()` returned. Settings, the shortcuts and the default apps were the ones that could
  lose the person's choices.
- Settings, started a second time while it is frozen, was silent for 25 s as the five apps of ST-A03 were.
- An echo or a dispatch sent before Quickshell knows the compositor's Lua syntax is refused once: it no longer counts as "not supported".

## The bench runs

Grassfield 1.0.0-rc20 (HEAD of 30 December), Omarchy 4.6.3, Hyprland 0.57.2 with `grassfield-compositor` loaded, 1366 x 768, 4 processors, 8 GB.
The captures are in `.dev/vm-bench/shots/` of the machine that ran them (not in the repository).

| # | What was done | What happened | Verdict |
|---|---|---|---|
| 1 | Boot; greetd logs the user in | Grassfield's session: menu bar, Dock, wallpaper; the extension loaded; the shell lowered its own effects on the software renderer (opaque material, Reduce Motion) | pass |
| 2 | Super+Return | the Terminal opened with its menus in the menu bar | pass |
| 3 | `kill -SEGV` the shell, once | "failure 1 of 3 within 600 s"; restarted by systemd; the window stayed; menu bar, Dock and the app's menus came back | pass |
| 4 | twice more within 30 s | "failure 3 of 3": restarts stopped, the safe mode notice drawn by the security process over the open window ("Your open apps keep running", Log Out, Try Again); Try Again brought the shell back | pass (see ST-L05) |
| 5 | `kill -STOP` the shell | the probe: "no beat for 80 s (8 looks in a row): SIGKILL"; back 94 s after the stop | pass |
| 6 | restart the shell, `kill -STOP` it one second later, before its first beat | no menu bar, no Dock; the probe said nothing; still stopped after 6 min 17 s, when the run ended | **fail**: ST-L04 |
| 7 | `kill -SEGV` the security process, session unlocked | restarted in about 20 s; the shell read "locked (stale)" meanwhile, then "fresh again (unlocked)" | pass (see ST-L07) |
| 8 | the same, screen locked | the windows stayed hidden the whole time; the new process took the lock again ("locking -> locked (acquired)"), the lock screen came back, the password opened it | pass |
| 9 | `kill -SEGV` the menu bridge | restarted; the Terminal's menu was read again | pass |
| 10 | a tray item (20 lines of Python) that answers `Properties.GetAll` with `a{ss}`, then with `a(si)` | the bridge died of SIGSEGV at each answer (`operator>>(QDBusArgument, QVariant)`, libdbus); at the fifth death "gave up: 5 crashes within the last hour; the registrar is not owned and no menu is served". Answers of type `s` and `i` did not crash it | **fail**: ST-B02, ST-B04 |
| 11 | from a sandbox whose `/.flatpak-info` is a FIFO, one call of `org.grassfield.Ongoing1.Publish` | the bridge's main thread sat in `open()` (`wait_for_partner`); every later call timed out, the caller gone or not; the unit stayed "active", never restarted | **fail**: ST-B01 |
| 12 | fill `$XDG_RUNTIME_DIR` (794 MB) with one file | "Write of grassfield-shell-beat failed: Atomic commit failed" every 3 s; after 120 s the probe sent SIGKILL to a shell that was answering; the security process restarted too | **fail**: ST-C02 |
| 13 | 300 notifications of 8 kB in 146 s | the shell stayed up (no restart), 457 MB to 528 MB of resident memory; the history file is 836 kB | pass |
| 14 | `kill -SEGV` Hyprland | the session ended, the Terminal with it; Grassfield's login screen 25 s later, with no word about what happened; after the password, a clean desktop, no note, the extension loaded as before | **fail**: ST-L01 |
| 15 | `error()` on the first line of `hypr/grassfield/core.lua`, log in | the session came up with the shell, 154 key bindings and the extension; Hyprland's own red bar ("Your config has errors: require("grassfield.core"): …") stayed across the top, above the menu bar | degraded, usable: ST-L03 |
| 16 | `shell.qml` and `security.qml` unreadable, log in | an empty green screen and a pointer. The journal: safe mode state written, then "the notice could not be shown (no notification server answered)". Super+Return opened the Terminal; no key logs out | **fail**: ST-L02 |
| 17 | `kill -STOP` the Terminal, start it again | the second start returned after 28 s with status 0: no window, no message | **fail**: ST-A03 |
| 18 | a program that takes memory until it dies (7 GB of 8), started as an app | the kernel killed that program only; compositor, shell, security process and Terminal kept running | pass |
| 19 | (by accident) a processor model on which Mesa's renderer crashes at the first frame | every compositor died at start; after three starts of Grassfield's login screen greetd ran Omarchy's, as designed; that one died too, and greetd started it again without end: a black screen, no text login offered | see "Notes from the bench" |

Not run then, though planned: all displays removed and put back (ST-V03; `hyprctl keyword` is not offered with the Lua configuration and the time
went elsewhere), a copy in Files ended by Shut Down (ST-F01), pinned clipboard items after a change of permissions (ST-A01), a frozen file
chooser (ST-A02), a dead network folder (ST-F02, ST-A04), a window shared while the Overview opens (ST-P01).

## The bench, replayed

After the corrections, on the same bench. A run whose result is "tests only" was not done on it: the automatic tests are all there is.

| # | What was done | What happened | Verdict |
|---|---|---|---|
| 4 | the shell killed three times | safe mode over the open windows; Try Again; after a try that did not hold, Omarchy offered at the next login | pass |
| 6 | the shell frozen before its first beat | the probe's words, then a new shell | pass |
| 10 | a tray item with malformed answers | the bridge refuses the answer and keeps running | pass |
| 11 | a sandbox whose `/.flatpak-info` is a FIFO | the caller is refused, the bridge answers the next call | pass |
| 12 | `$XDG_RUNTIME_DIR` filled | nothing killed; the person is told | pass |
| 14 | `kill -SEGV` Hyprland, with the extension in the report | the next session starts without it and says so; a click turns it on again | pass |
| 15 | an error in the compositor's configuration | said at the login, in Grassfield's words | pass |
| 16 | neither process can start | the compositor's own notice; Super+Shift+Q logs out; the other session after two in a row | pass |
| 17 | the Terminal frozen, then started again | a notice within seconds, with a way out | pass |
| 20 | the login screen frozen | ended by its watcher and started again by greetd (ST-L06) | pass |
| 21 | the event stream cut (ST-C01) | the shell ends with status 75 after two echoes, and comes back | pass |
| 22 | a helper that fails for good; the bridge that gave up (ST-L09, ST-B04) | the notice says what no longer works; a click starts it again | pass |
| 23 | the security process stopped (ST-L07, ST-C05) | "Security is restarting…", Try Now | pass |
| 24 | the portal and the bridges frozen (`kill -STOP`: ST-A02, ST-B03) | the service manager ends and restarts each one | pass |
| 25 | the clipboard's pinned items after a change of permissions (ST-A01) | set aside, not erased | pass |
| 26 | Log Out during a copy of 4.4 GB (ST-F01) | windows close, "Files is still working: Copying… When it has finished, this goes on by itself."; the copy ended whole (4,501 MB), then the login screen came by itself | pass |
| 27 | the only display removed, then put back, with Quick Settings open (ST-V03) | the same processes; menu bar, Dock and the open panel are on the display again | pass |
| 28 | the keyboard modes of the Dock and the Plateaus (ST-V05) | failed first (below); then Tab, a press elsewhere, Search, Esc, a pointer at rest and 60 s without a key each do what is written | pass |
| 29 | a share that stops answering while Files shows it (ST-F02) | failed first (below): then select, rename, New Folder, the card, the menu, another folder and back; "This folder is not answering." each time, the interface thread never inside the share (463 looks in 170 s), Try Again once the server is back | pass |
| 3 | the shell killed once, with the security process beside it | the shell is back, the security process is the same one | pass |
| 4 | the three deaths again, in a French session | the notice and its two buttons in French; "Réessayer" brings the desktop back, and "Log Out" (in the English run) the login screen | pass |
| 30 | a tray item whose menu has 450 entries, each with a submenu (ST-V01) | the menu opens and scrolls; a submenu is read when it is opened, and only that one; nothing left running once closed. Its last row ("more items are not shown") was not reached on the bench: tests only | pass |
| 31 | a window captured before, inside and after the Overview, opened three times (ST-P01) | the seven captures are the same to the byte; the windows go back to their places; no crash. A capture during the movement itself could not be arranged: the software renderer has no time for both | pass |
| 32 | a Terminal tab in a share that stops (ST-A04) | the other tabs take keys; a new tab opens in the home folder; only a background thread waits for the share | pass |
| 33 | the Viewer on a picture of a share that stops, at three moments (ST-A09) | failed first (below): the window did not close until the share came back; then it closes within 8 s each time, its menus and arrows answer, and a file opened from the dead share says so | pass |

**What only the bench found.** None of these was in the 84 findings; each is corrected, with a test.

- **Every window redrawn for ever when a frame is slow.** Qt takes a window for hidden when no frame callback came for 100 ms, and draws it whole
  when one comes. With a compositor slower than that, two or three windows kept it at 360 % of the processor with nobody at the computer, and
  `hyprctl` without an answer: most of the slowness the first runs blamed on the emulation. The session gives Qt one second (`docs/specs/compositor.md`).
- **The Dock.** A click whose release came late opened the icon's menu instead of the app, or both; a click during a stall was lost. The length of a press
  is now the one its events carry, not the time the shell took to read them.
- **Log Out waited for a window that had never been asked to close.** A request to a compositor that is busy for 5 s is dropped, not queued: it is sent
  again, three times.
- **The keyboard mode of the Dock ended as it began**, because of the correction of ST-V05: Hyprland drops a focus grab as a layer turns `Exclusive`.
- **The Plateaus lost their strip, or never stopped.** After four unanswered questions the shell asked no more, and a window sat in a group that nothing
  showed; and an answer that came late made the shell and the extension answer each other without end.
- **A slow start taken for a hang**: the probe killed a shell that was still loading, then its replacement. A process that works is given 240 s.
- **The login screen's interface outlived its compositor**, and the next one could not start beside it.
- **Files froze with a dead share although nobody touched it.** KDE's folder watch looks at each network folder every five seconds, on the thread that draws.
  Selecting an item (its tags), opening a folder and asking whether it may be written read the disk there too. The tests' stand-in for a share could show none of it.
- **The Viewer could not be closed.** Looking for codes in a picture began with a look at the file on the thread that draws, before the closing that ST-A09
  had bounded. Its menus, its documents and its start did the same.
- Quickshell reports a small file as written before it is: records that must survive (the crash notice, the marker of the lock) are read again.
- The lock screen without its padlock; a blink of the desktop as the lock came; "The configuration could not be read" said of a good one; a crash notice
  lost when the shell started slowly; the portal refused by its own start limit; Try Again without effect; logind asked twice a second for a lock
  it refuses.

## How the session is kept alive today

What the reading found in place, and the runs confirmed where a run is named.

| Part | Who restarts it | What catches a hang | When it gives up |
|---|---|---|---|
| Hyprland (uwsm `wayland-wm@`) | nobody: the session ends, greetd shows the login screen (run 14) | nothing | `grassfield-login`: two ends within 20 s start the other session once |
| The extension | in the compositor's process; `pcall(hl.plugin.load)`, loaded only when its ABI stamp and the running Hyprland match | nothing | not built: ADR-0041 step 6b |
| `grassfield-shell` | systemd, at once (run 3) | the probe, a beat every 3 s, SIGKILL after 80 s, 120 s under load (run 5): only after a first beat (run 6) | 3 failures in 600 s: safe mode (run 4) |
| `grassfield-security` (lock, idle, polkit, sheets) | systemd after 1 s (runs 7 and 8) | the same probe, on the lock state's beat | 5 in 300 s: Omarchy's sleep lock takes over; the probe starts it again after 30 s, doubling to 10 min |
| menu bridge, prompter | systemd on failure (run 9) | nothing: no `WatchdogSec` | menu bridge: 5 crashes in an hour, no menu until the next session (run 10) |
| portal (file chooser) | D-Bus activation, no `Restart=` | nothing | |
| helpers (automount, battery watch, crash watch, "Show in folder", settings portal) | systemd on failure, 5 times | nothing | end silently at their start limit |
| the login screen | greetd; the third start in 300 s runs Omarchy's (run 19) | nothing | |
| apps | nobody (each in its own scope; an app's death does not touch the session) | the shell's "not responding" for windows | |

## Session and supervision

| # | Level | Finding | Where | Proposed correction | Seen |
|---|---|---|---|---|---|
| ST-L01 | S0 | **A crash of the compositor caused by the extension comes back at every login, and nothing says a crash happened.** Hyprland's report names `grassfield-compositor`; the next session loads the same build without a look at it. ADR-0041 step 6b decided the answer (a report newer than the last login that names the extension: load nothing, say so, offer "Turn On Again"); it is not built, and no setting turns the extension off. The person sees the login screen, then a clean desktop, and has lost every open app with no explanation | `docs/decisions/ADR-0041-stability.md:1518-1522`; `config/hypr/grassfield/compositor.lua:261-295` (`M.choose`, no such check) | Build step 6b; a notice at the next login ("Grassfield stopped unexpectedly. Your apps were closed."), with Report; count the compositor's crashes in `grassfield-login` as it counts quick ends | B (run 14), C+ |
| ST-L02 | S0 | **When neither of the two shell processes can start, the screen is empty and says nothing.** The loop detector writes the safe mode state, which only the security process can draw; the probe's notice goes to the notification server the dead shell owned. Only Super+Return (a terminal) works; no key logs out or restarts | `packaging/bin/grassfield-shell-failed:139-140`; `packaging/bin/grassfield-shell-watchdog:154-166`; `config/hypr/grassfield/bindings.lua:400-401` | A last resort that needs neither process: `hyprctl notify` from the probe, a compositor binding for `grassfield-session-end logout`, and, when both fail in the session's first minute, the quick-end path of `grassfield-login` (the other session, once) | B (run 16) |
| ST-L03 | S2 | **An error in a module of the session's configuration shows Hyprland's raw error bar over the menu bar for the whole session.** The reading feared no shell at all; the run showed the session survives (shell, bindings and extension loaded) with what that module sets missing, and a bar in the compositor's words. `session.lua` is never checked before login (the login screen's `greeter.lua` is) | `config/hypr/session.lua:32,174-176`; `packaging/greetd/greeter.lua` | `grassfield-login` runs `Hyprland --verify-config` on `session.lua` before the session; on an error, start with the last configuration that verified, and say it in Grassfield's words | B (run 15) |
| ST-L04 | S1 | **A shell that hangs before its first beat is never killed.** The probe judges only a process that has already written a beat ("a restarted one before its first beat: never"). A hang during start, the heaviest moment, leaves no menu bar and no Dock, and the unit reads active | `packaging/bin/grassfield-shell-watchdog:200,222-224,249-251,283`; first beat at `shell/shell.qml:1472` | Bound "new": no first beat 60 s after `ActiveEnterTimestampMonotonic` (120 s under load) is a hang | B (run 6), C+ |
| ST-L05 | S1 | **Safe mode is a dead end when the cause stays.** Its card offers Try Again and Log Out; both lead back to the same failure. A slow loop (one crash every four minutes) is never caught by "3 in 600 s" | `shell/security/safemode/SafeModeCard.qml:25-26`; `packaging/bin/grassfield-shell-failed` | At the second safe mode of a session: "Start Omarchy at the next login" (`grassfield-login set omarchy`) and Report; a second, longer window for the count | B (run 4: the two choices), C |
| ST-L06 | S1 | **A login screen that hangs is watched by nobody.** Its compositor and its shell have no probe; the fallback to Omarchy's needs it to exit | `packaging/greetd/greeter.lua:14`; `packaging/greetd/` | The session's probe, or `WatchdogSec` on a small supervisor of the greeter | C |
| ST-L07 | S2 | **While the security process is down the desktop reads "locked" and refuses Apps and the Dock**, up to 10 minutes a round once it is at its start limit, and no password prompt (polkit) can appear. By design (fail closed), but nothing on the screen says why | `shell/services/LockClient.qml:55,221-235`; `shell/apps/AppsController.qml:141`; `shell/dock/Dock.qml:153,766` | Say it: one line in the menu bar ("Security is restarting…"), and Try Now | B (run 7: the stale read), C |
| ST-L08 | S2 | **An update installed under a running session leaves it on mixed versions.** QML loaded late comes from the new tree into the old process (the safe mode notice, the idle dimmer, Draw on Screen). The package only prints advice | `shell/security/safemode/SafeMode.qml:271`; `shell/security/idle/Idle.qml:788`; `shell/capture/Capture.qml:335`; `packaging/arch/grassfield-desktop.install` | Load these at start, or serve the session from a versioned tree that an update does not replace | C |
| ST-L09 | S2 | **Helper services end silently at their start limit and are never checked for a hang**: removable media, the battery watch, crash notices, "Show in folder", the settings portal | `packaging/systemd/grassfield-battery-watch.service:11-18` and its siblings | `OnFailure=` to one small unit that tells the person and offers a restart | C |
| ST-L10 | S3 | The loop detector's ledger and the safe mode state outlive the session that wrote them | `packaging/bin/grassfield-shell-failed:50-87` | `autostart.lua` removes both at login | C |
| ST-L11 | S3 | The probe reads the session's instance from the manager's environment once; a stale `GRASSFIELD_SESSION=1` in a later Omarchy session is believed | `packaging/bin/grassfield-shell-watchdog:90` | Read it at each look | C |
| ST-L12 | S3 | The memory limits of the security process were never measured (the unit says so), and gates C1 (eight hours) and R1 (forced restart) were never judged | `packaging/systemd/grassfield-security.service:93-101`; `docs/release/1.0-plan.md` | Judge C1 and R1 on the final candidate; gate R1's steps are runs 3 to 5 of this audit | C |
| ST-L13 | S3 | Fallback files under `/tmp` with predictable names | `packaging/bin/grassfield-lid:55`; `packaging/bin/grassfield-session-end` | `mktemp` in the runtime folder; refuse a file that is not the user's | C |
| ST-L14 | S3 | The spec says the shell restarts after 1 s; the unit says 100 ms | `docs/specs/security.md` ("Lock coverage"); `packaging/systemd/grassfield-shell.service:108` | Correct the spec | C |

## Shell, core

| # | Level | Finding | Where | Proposed correction | Seen |
|---|---|---|---|---|---|
| ST-C01 | S1 | **A lost event stream from the compositor is never noticed: the shell goes deaf and keeps beating.** Hyprland drops a subscriber whose queue overflows; Quickshell gets no sign. Windows, desktops and focus stop updating until the shell is restarted, and the probe sees a healthy process | `shell/platform/Compositor.qml:1794-1893`; `docs/specs/compositor.md:384-386` | An echo every 30 s through the extension's `event` dispatcher; two misses: exit non-zero, systemd restarts | C |
| ST-C02 | S1 | **A full runtime folder makes the probe kill a healthy shell, again and again, to safe mode.** The beat is a file; when it cannot be written the probe counts a hang. The lock state is a file in the same folder: stale, so the UI reads locked. The icon cache (up to 128 MiB) lives there too | `shell/services/ShellHealth.qml:82-99`; `packaging/bin/grassfield-shell-watchdog:200-211`; `shell/services/LockClient.qml:55,175-181`; `shell/services/ThemeIcons.qml:47,53` | The probe looks at the folder's free space before it judges, and says "no room" instead of killing; the shell drops its caches there when a write fails; the caches move to `$XDG_CACHE_HOME` | B (run 12) |
| ST-C03 | S2 | `recently-used.xbel` is read whole and parsed with a regular expression on the interface thread, without a size limit | `shell/services/RecentItems.qml:132-168`; `shell/search/Files.js:157-178` | A limit (4 MiB), the parse in the helper that already lists recents | C |
| ST-C04 | S2 | The shell's memory rises about 6 MB an hour by the unit's own note; `MemoryHigh` (3 GB) is reached after about 17 days of uptime and throttles the interface thread before `MemoryMax` kills | `packaging/systemd/grassfield-shell.service:114-130`; `docs/testing/gates.md:25` | Find the slope in gate C1's eight hours; until then, a restart offered at login past a threshold instead of a throttle | C |
| ST-C05 | S2 | The shell tries the security process once, 15 s after it stops answering, then waits for the probe | `shell/services/LockClient.qml:221-235` | With ST-L07 | C |
| ST-C06 | S2 | **Long-lived helpers of the shell are not started again when they exit**: the touchpad watcher (the trackpad can stay off), rfkill, the app list watcher, zoom, panel rotation, the statistics sampler. Two others already have the pattern (the clipboard helper, the Trash watcher) | `shell/services/Touchpad.qml:110-119`; `Rfkill.qml:90-97`; `Apps.qml:187-195`; `shell/platform/Zoom.qml:88-99`; `PanelRotation.qml:104-119`; `StatsSampler.qml:246,274,293` | One `KeptProcess` component with the back-off of `Clipboard.qml:419-449` | C |
| ST-C07 | S3 | Processes without a timeout that later work waits for (a `stat` outside its `timeout 5` keeps `Settings.loaded` false) | `shell/store/SettingsStore.qml:1035,1038`; `shell/shell.qml:564-570`; nine more in the reader's list | `timeout` on each; a default after it | C |
| ST-C08 | S3 | Disk reads left on the interface thread after URR-076 | `shell/platform/SessionConfig.qml:45-49,79-85,204`; `Brightness.qml:319-322`; `ReopenApps.qml:82-95`; `SystemInfo.qml:18-26`; `SessionKeys.qml:24-28`; `Compositor.qml:1546`; `PointerTheme.qml:272` | Asynchronous reads, as the store does | C |
| ST-C09 | S3 | A state file whose write fails is dropped without a word | `shell/lib/StateFile.qml:64-65` | Log once, keep the value in memory, try again | C |
| ST-C10 | S3 | Under an event storm each event runs seven parsers, and the window list is rebuilt quadratically | `shell/platform/Compositor.qml:136-143,1794-1893,2365-2374`; `FocusReturn.qml:60-68` | One dispatch by event name; an index by address | C |
| ST-C11 | S3 | A timer restarted by each window event can starve the topology update | `shell/platform/Compositor.qml:1649-1676` | A maximum wait | C |
| ST-C12 | S3 | Connect's callbacks never time out and nothing reconnects | `shell/services/Connect.qml:106-138,228-235` | A timeout and a reconnect timer | C |
| ST-C13 | S3 | Unbounded text taken from tools | `shell/platform/ConfigErrors.qml:70-74`; `shell/services/AgentUsage.qml:337-341` | A cap at intake | C |
| ST-C14 | S3 | The update check runs on a monotonic timer only: a laptop that sleeps a lot checks late | `shell/services/SoftwareUpdate.qml:265-271` | Compare wall-clock time at wake | C |
| ST-C15 | S3 | Two monitor refreshes per hotplug (not verified) | `shell/platform/Displays.qml:295-299,346-348` | Coalesce | C |
| ST-C16 | S3 | The lint that requires an error handler on sockets misses two forms | `tests/ci/socket_errors.py` | Cover `Connections { onError }` and the socket subtypes | C |

## Shell, visible surfaces

| # | Level | Finding | Where | Proposed correction | Seen |
|---|---|---|---|---|---|
| ST-V01 | S2 | **A tray menu with a few hundred entries stalls the shell.** The menu is rebuilt once per entry (n² delegates), and submenus are opened eagerly four levels deep. Past some size the stall reaches the probe's 80 s | `shell/menubar/TrayMenuNode.qml:18-20,55-64`; `shell/overlay/TrayMenu.qml:18`; `ui/Grassfield/Ui/PopupMenu.qml:114-125,498-501` | One rebuild per turn (`Qt.callLater`), 200 rows at most with "More…", submenus read when opened | C (the chain), M (the growth) |
| ST-V02 | S2 | The screen saver unmaps its exclusive layers in the same turn as it gives the keyboard back: the first key can go to the wrong place | `shell/saver/Saver.qml:138,151`; the rule in `shell/platform/KeyboardRelease.qml:4-6` | `KeyboardRelease`, as every other exclusive surface | C |
| ST-V03 | S2 | **After every display went away and one came back, a popup can stay "open" on a display with an empty name**: the menus are held, tiling by hover is refused, tooltips are off, Search opens with no window | `shell/platform/ScreenChoice.js:37-39,60-64`; `shell/services/Popups.qml:209,224-236`; `shell/platform/MenuBridge.qml:428` | `replacement()` treats `""` as gone when a display exists | M (the function, under node), not run on the bench |
| ST-V04 | S3 | Search accepts a query of any length, and the calculator's first pass is quadratic in spaces (60,000 spaces: 3 s) | `shell/search/Calc.js:51,303-306`; `shell/search/SearchPanel.qml:709-715` | `maximumLength: 1024`, a length guard in `Calc.answer` | M |
| ST-V05 | S3 | The keyboard modes of the Dock and of Plateaus hold the keyboard with Escape as the only way out | `shell/dock/Dock.qml:1677,1849,1872-1875`; `shell/plateaus/Plateaus.qml:130-144,290,392` | End on a click elsewhere and after a time without a key | C |
| ST-V06 | S3 | Draw on Screen leaves an invisible layer over every display if its capture phase sticks | `shell/capture/CaptureDraw.qml:41-42,207,210,240` | A timer on the phase | C |
| ST-V07 | S3 | The cover shown at log out restarts its hold at every call | `shell/overlay/ExitCover.qml:30-38,60-62,83-110` | One hold, a maximum | C |

## Compositor extension

Code that runs inside Hyprland: a fault here is a fault of the whole session.

| # | Level | Finding | Where | Proposed correction | Seen |
|---|---|---|---|---|---|
| ST-P01 | S0 if it fires | **On Hyprland 0.57 the extension keeps raw pointers to window transformers that the compositor may free while a window is captured.** The transformers report "inactive" during a capture; `removeInactive()` then frees them; the Overview, Stages and the open animation later write through the pointers they kept. The start: a window shared through the portal while one of the three runs | `compositor/src/HyprCompat.hpp:1112-1121,1148-1150,1191-1198`; `Sprout.cpp:38,94-105`; `Overview.cpp:211-225`; `Stages.cpp`; `main.cpp:221-225` | `active()` answers `m_active` alone and the capture is handled in `transform()`; or look the transformer up in the window's list at each use. Then the scenario under ASan in a nested 0.57 | C |
| ST-P02 | S2 | A window drag that was released but never finished (a tab dropped on a client that hangs) cancels pointer motion without a limit | `compositor/src/ToplevelDrag.cpp:621-637,649-656,662-679` | Two seconds for the released phase | C |
| ST-P03 | S2 | No limit on a client's protocol objects, and every pointer motion walks all of them | `compositor/src/ToplevelDrag.cpp:224-248,850-914`; `AppmenuServer.cpp`; `DragIcon.cpp:101-110` | 16 per client | C |
| ST-P04 | S2, S0 if it fires | The monitor recovery drives the backend's internals and a blocking mode set, without a rate limit | `compositor/src/MonitorReapply.cpp:76-92,139-156,187-210` | One at a time, one per second; read `shell/lib/MonitorRecovery.js` for the caller's cadence | C |
| ST-P05 | S2 | Keep on Top lowers and raises every kept window at each frame over a zoomed window | `compositor/src/KeepOnTop.cpp:113-159,195` | Only when the order changed | C |
| ST-P06 | S2 | Capture privacy damages the whole monitor at each change of "being captured" (a lead for URR-077) | `compositor/src/CapturePrivacy.cpp:57-69,81-94` | Damage the windows concerned | C |
| ST-P07 | S3 | Missing null checks | `compositor/src/Tiling.cpp:1408-1409`; `Minimize.cpp:499`; `HyprCompat.hpp:549`; `LayerPointer.cpp:88-89` | Check | C |
| ST-P08 | S3 | Stray windows gathered while the live window list is walked by reference (an output unplugged with floating windows) | `compositor/src/Tiling.cpp:1707-1727` (a copy at `:1593`) | Walk a copy | C |
| ST-P09 | S3 | The ABI stamp keeps the minor versions of four libraries whose private members the extension reads | `compositor/abi-stamp.cmake`; `ClientChrome.cpp:61-62`; `MonitorReapply.cpp:63-68` | The full versions in the stamp | C |
| ST-P10 | S2 | Work that blocks the compositor's thread: a `popen` of up to 5 s at the first parse of the configuration, file probes on a mount that may hang | `config/hypr/grassfield/compositor.lua` (`M.vetted`); `compositor/src/core/FileProbe.cpp`; `ClientChrome.cpp:283-289` | Out of the thread, or a deadline | C |
| ST-P11 | S3 | C++ that can throw inside a libwayland callback | `compositor/src/Stages.cpp:1407-1429` | `gf::guarded` | C |
| ST-P12 | S3 | A restore that fails loses the window's saved place | `compositor/src/Minimize.cpp` (`restore()`) | Take the place after the move succeeded | C |

## Bridges and helpers

| # | Level | Finding | Where | Proposed correction | Seen |
|---|---|---|---|---|---|
| ST-B01 | S1 | **Any program of the session can freeze the menu bridge for good.** To name the caller of `org.grassfield.Ongoing1`, the bridge opens `/proc/<pid>/root/.flatpak-info` on its main thread with a blocking `open()`; a caller whose file is a FIFO stops it there. App menus, the tray, the sleep inhibition of players and the badges stop, and systemd sees an active unit | `bridges/menu-bridge/src/OngoingObject.cpp:32-36,201-203` | `O_NONBLOCK | O_NOFOLLOW` and `fstat` `S_ISREG`, as `bridges/prompter/src/Identity.cpp:232` already does | B (run 11), C+ |
| ST-B02 | S1 | **Any tray item can crash the menu bridge with one answer.** The reply to `GetAll` is cast to a map without a look at its signature; `a{ss}` or `a(si)` is a segmentation fault. The other casts of the bridge check first | `bridges/menu-bridge/src/TrayPictures.cpp:166-168` | `m.signature() == "a{sv}"` before the cast; a test with the two answers of run 10 | B (run 10), C+ |
| ST-B03 | S2 | No `WatchdogSec` on the menu bridge, Connect or the prompter: one that hangs stays "active" (run 11) | `packaging/systemd/grassfield-menu-bridge.service`, `grassfield-prompter.service`, `grassfield-connect*.service` | `Type=notify` units with `WatchdogSec=30` and a ping from the event loop | B (run 11), C |
| ST-B04 | S2 | **After five crashes in an hour the bridge serves no menu until the next session**, and nothing tells the person. With ST-B02, five messages from any program do it | `bridges/menu-bridge/src/Bridge.cpp:578`; `docs/specs/menu-bridge.md:150-154,192-194` | A notice with Try Again; forget crashes after an hour without one | B (run 10) |
| ST-B05 | S2 | A restart of the bridge forgets every screen saver inhibition (the cookies are in memory): the screen locks in the middle of a film | `bridges/menu-bridge/src/ScreenSaver.cpp:100-224` | Keep the cookies in the runtime folder | C |
| ST-B06 | S2 | Connect's pointer return casts a message before it checks who sent it | `bridges/connect/input/PointerReturn.cpp:44,55` | Check first | C |
| ST-B07 | S3 | A null dereference after `sendError()` | `bridges/menu-bridge/src/Bridge.cpp:241,251` (the client is cleared at `:791`) | Return after the error | C |
| ST-B08 | S3 | The notification watcher retries every 5 s for ever with a blocking call of 2 s | `bridges/menu-bridge/src/NotifyWatch.cpp:111,116,136` | A back-off, an asynchronous call | C |
| ST-B09 | S2 | A scheduled backup has no overall time limit: a `restic` that hangs stops every later backup without a word | `packaging/systemd/app-org.grassfield.Settings@backup.service` (`TimeoutStartSec=infinity`); `apps/backup/src/engine.cpp:55` | A limit (twelve hours), and the failure said | C |
| ST-B10 | S3 | Small ones: the battery watch exits 0 on a machine without a battery at start and never looks again; the prompter does not retry the system bus; Connect's engine is restarted three times and never again | `packaging/bin/grassfield-battery-watch:216`; `bridges/prompter/src/main.cpp:257`; `bridges/connect/` | Retry with a back-off | C |

## Files and Settings

| # | Level | Finding | Where | Proposed correction | Seen |
|---|---|---|---|---|---|
| ST-F01 | S0 | **Log Out, Restart and Shut Down kill a copy or a move in progress without a question.** Files holds a sleep inhibitor only; the progress window accepts its own closing while jobs run; the session's end counts windows, not work. What a half-moved folder looks like afterwards depends on KIO | `apps/files/src/sleepblock.cpp:35-37`; `apps/files/qml/ProgressWindow.qml:55-61`; `packaging/bin/grassfield-session-end:212-231,404-448` | A second inhibitor (`shutdown`, `delay`, then the question of the session's end: "Files is still copying 3 items"); the progress window refuses to close while a job runs; a journal of unfinished jobs shown at the next start | C+ |
| ST-F02 | S1 | **One-item operations read the disk on the interface thread**: rename, duplicate, Put Back, permissions, a destination check. On a network folder that stopped answering, the Files window, the desktop's file operations and the Open and Save panels freeze. The spec says these are off the thread | `apps/files/src/filesapp.cpp:255-257,1576-1577,3037-3040,4419,5062,5125-5126,5243-5244`; `foldermodel.cpp:3147`; `docs/specs/files.md:568-574` | The worker pool that batches already use; a deadline and "This folder is not answering" | C |
| ST-F03 | S1 | Selecting items reads their content type on the interface thread (up to 100 files), to build the menu | `apps/files/qml/GlobalMenu.qml:86-91`; `BrowserTab.qml:1492-1505`; `filesapp.cpp:981-996,1043-1057,5874-5877` | From the listing's cached type; else asynchronous | C |
| ST-F04 | S2 | The thumbnail channel has no watchdog | `apps/files/src/foldermodel.cpp:2189-2234` | A deadline per request | C |
| ST-F05 | S2 | One thread per task, without a cap | `apps/files/src/workers.cpp:52-60` | A pool | C |
| ST-F06 | S2 | Closing Settings during a change that asks for a password ends the process between two steps (Remote Login: enabled but not started) | `apps/settings/src/busjobs.cpp:38-58`; `systembus.cpp:2243-2253,2287-2296`; `apps/settings/qml/Main.qml:170` | Finish or undo before the exit | C |
| ST-F07 | S3 | A font is installed after a look at four bytes; a damaged one is then loaded by every app, the shell included | `apps/settings/src/fontfiles.h:21-24,49-76` | `fc-scan` in a child before the commit | C |
| ST-F08 | S3 | Settings and the shell write `grassfield.json` without a common lock | `apps/settings/qml/ConfigStore.qml:88-136` | One writer (the shell), or a lock file | C |
| ST-F09 | S3 | A model replace that signals stale rows | `apps/files/src/listingmodel.cpp:87-120` | Reset when the size changed | C |
| ST-F10 | S3 | A write whose result is ignored | `apps/settings/src/backend.cpp:1799-1810`; `applicationslogic.cpp:961-965,1155-1160` | Check and say | C |
| ST-F11 | S3 | An external display can be set to 0 % by DDC; the laptop panel has a floor of 1 % | `apps/settings/qml/System.js:858,893` | The same floor | C |
| ST-F12 | S3 | A drop from another app blocks the interface for 1.5 s | `apps/files/src/filesapp.cpp:1542` | Asynchronous | C |

## Other apps

| # | Level | Finding | Where | Proposed correction | Seen |
|---|---|---|---|---|---|
| ST-A01 | S0, narrow | **Pinned clipboard items are erased when their folder "breaks a rule"**: a mode other than 0700 (a home folder restored without its permissions), an index it cannot read, an older version of the index (there is no migration). The helper logs one line and starts empty | `apps/clipboard-helper/src/diskstore.cpp:222-226,240-249,254-259,267-272`; `helper.cpp:133,298-300` | Repair the mode when the owner is right; set the folder aside (`pinned.unreadable-<date>`) instead of erasing; a migration branch | C |
| ST-A02 | S1 | **A file chooser process that hangs takes the Open and Save panels of every app with it.** The portal is started by D-Bus, has no `Restart=`, no watchdog, and its deadlines run on the thread that hangs | `apps/portal/src/requesthost.cpp:265-270`; `packaging/systemd/grassfield-portal.service:17-21` | `WatchdogSec=20` with a ping from the event loop | C |
| ST-A03 | S1 | **Starting an app whose running instance is frozen waits 25 s and then does nothing**, for Terminal, Store, Activity, Memos and Messages: the second start asks the first over D-Bus with a blocking call | `apps/terminal/src/terminalinstance.h:76-97`; `apps/store/src/storeinstance.h:82-101`; `apps/activity/src/activityapp.cpp:968-978`; `apps/memos/src/memosinstance.h:64-73`; `apps/messages/src/messagesinstance.h:61-70` | Two seconds, then a small window: "Terminal is not answering", Wait, Force Quit | B (run 17) |
| ST-A04 | S1 | The Terminal checks the working folder with a blocking call at each save of its state: a dead network folder freezes every Terminal window | `apps/terminal/src/session.cpp:707-714`; `apps/terminal/qml/Main.qml:63-73,343-362` | Off the thread, or trust the shell's report of the folder | C |
| ST-A05 | S1, by design | Every Terminal window and tab is one process (ADR-0102): one crash, or the kernel choosing it when memory is short, ends every running job | `docs/decisions/ADR-0102-*.md`; `apps/terminal/src/` | Keep the design; write the open tabs' folders and titles at each change (done) and say after a crash what was running; consider a process per window after the 1.0 | C |
| ST-A06 | S2 | The Store runs pacman in a terminal for three kinds of install without a shutdown inhibitor (a known limit of the spec) | `packaging/store/grassfield-store-run:37,43,275` (a file of the security review); `docs/specs/store.md:604-608` | The inhibitor its other operations already take | C |
| ST-A07 | S2 | The Terminal's memory is capped per pane only (768 MiB each), and Print formats the whole scrollback on the interface thread | `apps/terminal/src/session.cpp:39-40,467,963-967`; `terminalapp.cpp:425-441` | A budget per process; print from a worker | C |
| ST-A08 | S3 | Pictures drawn in the Terminal are decoded without an allocation limit (the other apps set one) | `apps/terminal/src/session.cpp:63-80` | `setAllocationLimit` | C |
| ST-A09 | S3 | Preview waits for its workers on the interface thread at quit | `apps/preview/src/previewapp.cpp:328-339,369-374,388` | A deadline | C |
| ST-A10 | S3 | A read of the configuration that hangs blocks later changes of appearance for other toolkits | `apps/portal-settings/src/settingsbackend.cpp:155-161,257-261` | A deadline | C |
| ST-A11 | S3 | The portal started before the display is reachable stays without an interface for its lifetime | `apps/portal/src/main.cpp:55,86` | Exit, to be started again | C |
| ST-A12 | S3 | The Store decides a pacman lock is stale by the process name alone | `apps/store/src/storebackend.cpp:1992-2027` | The lock's own pid and start time | C |
| ST-A13 | S3 | The clipboard helper calls `fsync` inside its only event loop | `apps/clipboard-helper/src/diskstore.cpp` | A worker | C |

## What is solid

Found by the reading, and shown by a run where one is named.

- **Two processes.** The lock, idle, polkit and the password sheets live apart from the shell: a crash of the shell cannot unlock the screen,
  and the compositor keeps a lock whose client died (run 8). Everything fails closed.
- **Every single crash is caught** (runs 3, 5, 7 and 9), a crash loop ends at the third failure with a notice drawn by the other process (run 4), and
  the probe is patient under load (120 s in run 12).
- **Apps never die with the shell** (runs 3 and 4), each app runs in its own scope, and the kernel's memory killer took the guilty program, not the
  session (run 18). The compositor's unit has `OOMPolicy=continue`.
- **The extension** has no function hooks, no threads, no sleeps and no child processes; almost every entry point is wrapped so that an
  exception cannot cross into the compositor; it refuses to load on another build of Hyprland than its own, and unloads step by step.
- **State files** are bounded, written atomically and keep a last good copy (the settings store, the apps); a damaged `grassfield.json` is set
  aside. Every `JSON.parse` of the shell is in a `try`.
- **The shell lowers itself** on a software renderer (run 1), and says in plain words when the lock cannot work ("The screen is not locked: the
  system file that checks your password is missing… Click to repair it": seen on the bench before `omarchy-apply-lock` had run).
- **Intake is bounded**: notifications (4,000 characters, a history of 200; run 13), menus read from apps (depth 8, 2,000 items), clipboard reads,
  pictures (allocation limits, `sourceSize`, asynchronous). No `eval` and no QML built from input.
- **The login path falls back**: Grassfield's login screen gives way to Omarchy's at its third start (run 19), and two quick ends of the session
  start the other one.

## Notes from the bench

- run 19 is the bench's own fault (QEMU's emulation of AVX2 gathers faults in Mesa's compiled code), not Grassfield's, and the bench now avoids
  it. It showed one true thing: on a machine where no compositor can draw, Grassfield's fallback and Omarchy's login screen both fail and
  greetd restarts for ever on a black screen. Omarchy alone would do the same. A text login on another console is the way out; it is not said
  anywhere.
- `hyprctl` answered "IPC didn't respond in time" several times while the machine was loaded. The shell talks to the same socket; ST-C01 is
  about what it does when the other socket, the events, is lost.
- At start under load the accessibility registry logged "Disabling unresponsive app" for the shell, then enabled it again 50 s later. Worth a
  look with Orca in gate A1.

## Not checked

Real graphics drivers (Intel, AMD, NVIDIA) and their resets; suspend, the lid, a battery; a second display, hotplug, mixed scales; sound;
Bluetooth; a network that comes and goes; removable disks; a real phone; eight hours of use (gate C1) and the memory slope of ST-C04; an
update of Hyprland, Qt or Quickshell under an installed Grassfield (the hold packages); the update helper and the compositor's rebuild; the
session without the extension (gate C2); the screen reader. Read in part or not at all: most of `Tiling.cpp`, the Store's backend, Backups,
Messages, Connect's core and the prompter's internals.

## The plan

One focused pull request each, with a test that fails before; the bench run that shows it is named. None is a new feature (Q-163): each one
removes a way to lose the session or the work. The files of the security review (gate R12) are marked.

**First: what a run already showed, and is small.**

| Order | Correction | Finding | Size | Proof |
|---|---|---|---|---|
| 1 | The probe bounds the wait for a first beat | ST-L04 | about 20 lines of `grassfield-shell-watchdog` | `tests/shell` on the probe; run 6 |
| 2 | The bridge checks the reply's signature | ST-B02 | 1 line and a unit test | the two answers of run 10 |
| 3 | The bridge opens the caller's file without blocking | ST-B01 | 3 lines and a unit test | run 11 |
| 4 | The probe tells a full runtime folder from a hang; the caches leave that folder | ST-C02 | probe and `ThemeIcons.qml` | run 12 |
| 5 | A second start of an app answers in 2 s, with a window | ST-A03 | five small files, one shared helper | run 17 |
| 6 | A notice and Try Again when the bridge gave up; forget old crashes | ST-B04 | bridge and one notice | run 10 |

**Second: the two dead ends and the crash that repeats.**

| Order | Correction | Finding | Proof |
|---|---|---|---|
| 7 | ADR-0041 step 6b: after a crash that names the extension, load nothing and say so; a notice at the next login after any crash of the compositor | ST-L01 | run 14, twice |
| 8 | A last resort without the shell: `hyprctl notify`, a key to log out, the other session after a first minute without either process | ST-L02 (security review: the probe; the binding) | run 16 |
| 9 | Safe mode offers Omarchy at the next login, and Report | ST-L05 (security review: `shell/security/`) | run 4 |
| 10 | `session.lua` verified before the session | ST-L03 | run 15 |

**Third: work in progress.**

| Order | Correction | Finding | Proof |
|---|---|---|---|
| 11 | Files holds the end of the session while it copies, and its progress window does not close | ST-F01 | a copy and Shut Down on the bench |
| 12 | Pinned clipboard items are set aside, never erased | ST-A01 | a unit test on `diskstore`; `chmod 755` on the bench |
| 13 | The portal and the bridges answer a watchdog | ST-A02, ST-B03 | `kill -STOP` on the bench |

**Fourth: freezes that need a start from outside.** ST-C01 (the event stream), ST-F02 and ST-F03 and ST-A04 (dead network folders), ST-V01
(large tray menus), ST-V03 (displays gone), ST-P01 (the capture path on 0.57, under ASan first), ST-C06 (helpers kept alive).

**Then** the S2 and S3 rows, in the order of the tables, and the measures no bench gives: gate C1's eight hours with the memory slope
(ST-C04, ST-L12), and gate R1, whose steps are runs 3 to 5 of this audit, on the owner's laptop.

**The bench stays.** `just vm-bench build`, then the runs of this document by hand (`docs/testing/vm-bench.md` lists them with their
commands). Each correction above adds its run to that list; turning the list into one command that judges itself is worth doing once the first
six corrections are in.
