# ADR-0105: The system's snapshots in Settings

Status: Proposed · Date: 2026-12-26 · Decider: owner (decision Q-130 of 2026-12-26), design by the integrator · Related:
ADR-0104 (backups of the home folder: another subject), ADR-0030 and ADR-0033 (root helpers through pkexec: the rules followed
here), ADR-0019, R12 (security review), `docs/specs/backup.md`, `docs/specs/updates.md` (Omarchy's snapshots are the rollback) ·
Number: 0105 (0079 in its request, a number another decision already had)

**Security-sensitive (R12).** This ADR adds a program that runs as root. It needs the dedicated security review before it ships.

## Context

Omarchy takes a snapshot of the system with snapper before each update, keeps the last five, and lets one start from them. Until
now Settings said nothing of them. The owner decided (Q-130) that Settings shows them, creates one and starts the computer from
one. Restoring one stays Omarchy's.

Read on 2026-12-26 in Omarchy's repository (ed8a3fcb, `bin/omarchy-snapshot`, `default/snapper/root`,
`install/config/snapper.sh`), not run on a real Omarchy:

- One snapper configuration, `root`, for `/`. It allows no ordinary user, so even the list needs root.
- Two start-up programs. With systemd-boot, `/var/lib/omarchy/boot/entries` (tab-separated: profile, entry, title) names each
  snapshot's start-up entry and `bootctl set-oneshot` starts one once. With Limine the choice is made in Limine's own menu: a
  running system cannot make it.
- A restore replaces the system's subvolume. It is a different program for each of the two, and it asks its own questions.

## Decision

### 1. A root helper of four verbs

`/usr/lib/grassfield/grassfield-snapshot-helper`, started only by `pkexec` through its own actions, one per verb:

| Verb | What it does |
|---|---|
| `list` | the snapshots of the `root` configuration as snapper's own JSON (number, date, description), what starts the computer, and the numbers it can start from |
| `create` | one snapshot of `root`, described "Grassfield Settings", then snapper's own clean-up of the numbered ones; with systemd-boot, waits up to two minutes for its start-up entry; then the list again. Refused (`software`) while pacman's database is locked or one of Grassfield's programs installs or removes (ADR-0037, ADR-0108): packages half replaced are no state to go back to |
| `boot N` | systemd-boot only: arms the entry of snapshot N for the next start, once, after checking that the entry and its image exist and that no restore of Omarchy's waits for that start |
| `cancel` | takes back what `boot` prepared, and nothing else: only when the next start is one of the snapshots' entries |

It follows ADR-0030 and ADR-0033 c: bash with `-p`, started again under `env -i`, arguments checked against closed forms before anything else,
no variable read, no Omarchy script run, absolute program paths. It writes nothing itself. It never deletes a snapshot by
number and never restores one.

Omarchy's files are read as data, only when they are root's own and no one else can write them: `state` (what starts the computer),
`entries` and `restore/journal` under `/var/lib/omarchy/boot`. The start-up partition comes from `bootctl --print-boot-path`, not from
Omarchy's `omarchy-boot-partitions`. After `create`, the entry is built by Omarchy's own snapper plugin and service: the helper only
waits for it.

`list` also says which snapshot the next start is prepared for, from the start-up program's own variable.

Each action has the helper's path and its verb (`org.freedesktop.policykit.exec.argv1`), is refused outside an active local session, and
says in its message what is about to happen:

| Action | Rights | Why |
|---|---|---|
| `org.grassfield.snapshots.list` | `auth_admin_keep`, implies `create` and `cancel` | the list says when the system was updated; one password covers the list, a new snapshot and taking back a start for a few minutes |
| `org.grassfield.snapshots.create`, `.cancel` | `auth_admin_keep` | neither changes the system that runs |
| `org.grassfield.snapshots.start` (`boot N`) | `auth_admin`, never kept | an older system may have a flaw that an update repaired: the password is asked for each time, with its own message |

A passwordless list was rejected: it would let any program of the session start a root program.

### 2. In Settings

One sheet, "System Snapshots…", where snapper has a `root` configuration. General > Updates leads to it (Q-108: one goes back after an
update), and so does General > Backups, where people look for it and learn that it is not a backup. It takes the place of the three
terminal commands Updates had at first (`omarchy-snapshot list`, `create`, `restore`). The sheet reads the list only when the
person presses its button (it needs the password), and says what a snapshot is not: it is on this disk and does not hold the home
folder. "Start From It…" is confirmed, then Settings asks the session to restart. When something holds the restart back, the start stays
prepared: the sheet marks that snapshot and offers "Cancel…". With Limine the sheet says to choose the
snapshot in the start-up menu.

When the computer runs from a snapshot (`/proc/cmdline`), both panes say that changes to the system will not be kept, and offer
"Restore This System…", which opens Omarchy's own restore in a terminal, only then, as Software Update does for Omarchy's own steps.

### 3. What stays out

Restoring from Settings, deleting a snapshot, changing how many are kept, scheduling them, and any write to the start-up
program's configuration.

## Consequences

- Four polkit actions and one root program more: both in the R12 review's list (`docs/specs/security.md`).
- A snapshot made by hand counts among the five that Omarchy keeps: the oldest one leaves. The sheet says so.
- The format of `/var/lib/omarchy/boot/entries` is Omarchy's own and may change: anything the helper does not recognise means "cannot be started from here", never
  a guess.
