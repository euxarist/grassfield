# ADR-0124: The session stays up, and says what it lost

Status: Accepted (asked by the owner, 2026-12-30: "zero crash and maximum stability") · Date: 2026-12-30 · Decider: owner (the need); the lead, by
delegation, for the way · Amends: ADR-0034 (section 5: a pinned store that breaks a rule), ADR-0041 (step 6b: a crash of the compositor; the liveness
probe) · Related: ADR-0019 (run mode), ADR-0035 (decision 3-15), `docs/testing/stability-audit-2026-12-30.md`

## Context

The stability audit of 2026-12-30 found 84 ways for the session, the desktop or work in progress to be lost, or for a part of the desktop to stop
answering. Most corrections stay inside one module and need no decision: they are in the specs, with the finding's number (ST-…). The ones below cross
modules, change a rule that another decision wrote, or decide who may end a process.

A crash cannot be excluded: the compositor, the graphics driver, Qt and the applications are other people's code. What can be decided is that no single
crash or hang ends more than itself, that what stopped comes back by itself, that nothing repeats without an end, and that the person is told.

## Decision

1. **Every long-lived process is watched from outside, by one that does not depend on it.** The four D-Bus services with an event loop (menu bridge,
   Connect, prompter, portal) have a systemd watchdog (`WatchdogSec=`), fed by a timer of the watched event loop itself, never by another thread
   (`apps/watchdog.h`). The shell and the security process keep the liveness probe of ADR-0041, not a watchdog: the probe asks more questions before it
   kills (a loaded machine, a full runtime folder, a process that is only slow to start).
2. **A process that never gave a sign of life is a hang too.** The probe gives it 60 s from its unit's start (120 s on a loaded machine), and twice as long
   after each kill for that reason, 480 s at most: a slow machine is never driven to safe mode by its own supervision.
3. **No room is not a hang.** When the runtime folder cannot be written, the probe kills nothing: it says so, and the shell drops what it can write again.
4. **Who may restart what.** systemd restarts, the probe kills a hang, the shell may ask for the security unit's *start*. The shell asks for a *restart* once
   in its life at most, and only when that process never published its state. A lock is never opened by any of this: no state is still "locked".
5. **A shell that no longer hears the compositor ends itself** (exit 75, a session only) after two proven losses. Quickshell has no way to subscribe
   again; a shell that looks alive and is deaf is worse than one that comes back in seconds.
6. **After a crash in the extension, one session without it.** `grassfield-login` reads the crash report Hyprland wrote. When it names
   `grassfield-compositor`, the next session loads no extension, says so, and turns it on again at a click; the session after that loads it by itself. The
   desktop works without the extension (gate C2), so this costs title bars for one session, and prevents a loop of logins that crash.
7. **What the person chose to keep is never erased because it cannot be read.** Pinned clipboard items get their modes back when they are still the person's own;
   what still cannot be read is set aside, unread, beside the store. A clear of the pinned items deletes what was set aside too: never fewer deletions than
   asked (ADR-0034, section 6). The history store, a copy with a retention, is still deleted.
8. **The session does not end over a copy unasked.** Files says what it is doing in a locked file of the runtime folder, and `grassfield-session-end` asks. A
   file nobody locks says nothing, so a crash of Files never holds the session. logind's "shutdown" lock is taken in the mode "delay" only: it never refuses.
9. **Two writers of `grassfield.json`, one rule.** The shell and Settings write it only while it still is what they read, under a lock on its folder
   (`flock`, no lock file), and make their change again on the new file otherwise. A lock that cannot be had never blocks a setting.
10. **The interface's thread waits for no disk, no other process and no network** beyond a bounded, short time. A local path is not a local disk (a network
    share, a FUSE mount): what must be read is read elsewhere, with a time after which the interface says that the folder is not answering. The thread that reads
    holds no lock that the interface takes: the type of a file is found by `apps/filetype.h`, since QMimeDatabase keeps one lock for the process while it reads.
11. **There is always a way out that needs neither process.** With no notification server, the compositor shows the notice itself (`hyprctl notify`), and
    Super+Shift+Q logs out: the menu asks when the shell answers, `grassfield-session-end` runs when it does not, and never by force. Safe mode that comes back after
    Try Again offers Omarchy at the next login: the security process runs `grassfield-login set omarchy`, the account's own choice, nothing privileged.
12. **A helper that stopped for good says so.** The five helpers whose end was silent start `grassfield-helper-failed.service` when they fail
    (`OnFailure=`): one notice, and the helper starts again at a click. Nothing restarts by itself past its start limit.
13. **The runtime folder holds no cache.** It is memory, and the sockets, the beats and the lock state are in it. The copies of icons and pictures are in the
    cache folder of the account, with the same limit (128 MiB), and are emptied at each start (`PRIVACY.md` says so).

## Consequences

- New waits become visible instead of silent: "This folder is not answering", "Security is restarting…", "App menus are not shown in the menu bar", "Terminal is
  not answering". Each is a sentence with what to do, in the two languages.
- A watchdog can end a service that is only very slow. Each unit's file says what its longest known wait is and why the time is longer.
- Security review (R12), done on 2026-12-31 by three readers other than the author, agents and not people, on 796538b54: no blocker; two major points and the minor ones are in
  `docs/testing/stability-audit-2026-12-30.md`, "The security read of the corrections", with what became of each. It covers the probe, the loop detector, safe mode (a third fixed command, and the pinned hash of `SafeMode.qml` moved with it), the
  prompter's unit and source, `LockClient`, the login screen's watcher, `grassfield-login`, `grassfield-lid`, `grassfield-session-end`, the Log out key and
  `grassfield-store-run`.
- Not decided here, and left to the owner: whether Log out joins the keys that Settings cannot turn off (R-6.14.11 names three; the notices name this key), a journal of the copies a power cut interrupted (a new feature, Q-163), and the memory threshold of gate C1.

## Alternatives

| Alternative | Why not |
|---|---|
| `sd_notify` watchdog for the shell and the security process | `qs` cannot send it from its event loop without a helper process per beat, and systemd cannot tell a hang from a full runtime folder |
| Restart the compositor in place after a crash | Hyprland is the display server: its clients go with it. Nothing outside it can keep them |
| Never load the extension again after a crash | A crash that a driver or an update caused once would take the title bars for good, and the person would not know why |
| Refuse the shutdown while a copy runs (`block`) | The person decides when the computer stops; "Anyway" must stay possible, and a battery at its end does not wait |
