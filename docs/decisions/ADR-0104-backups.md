# ADR-0104: Backups of the home folder with restic

Status: Proposed · Date: 2026-12-26 · Decider: owner (decision Q-129 of 2026-12-26), design by the integrator · Related: cahier
des charges § 13 (Q-129, Q-130) and § 10 (nothing is changed in Omarchy), ADR-0105 (the system's snapshots: another subject, with
root), ADR-0019 (run modes), ADR-0020 (persisted files), ADR-0035 (the Vault is the Secret Service), ADR-0052 (In Progress),
ADR-0057 and `docs/specs/files.md` (Files), R12 (security review), `docs/specs/backup.md` · Number: 0104 (0078 in
its request, a number another decision already had)

**Security-sensitive (R12).** The key that opens every file of the person is made, stored and shown by this work. Nothing in it
runs as root, but the handling of the key (section 4) needs the dedicated security review before it ships.

## Context

Grassfield has no backup. Omarchy keeps snapshots of the system (`/`, never `/home`), on the same disk, for the last five
updates: they bring a system back, not a file, and they are lost with the disk. The owner asked for an equivalent of the hourly
backups people know from other systems, restorable with or without a connection, or from a place on the computer itself
(Q-129).

Measured on 2026-12-26 with restic 0.16.4 and 0.20.0 (a scratch home of 2.1 GB in 60,300 files, one container, SSD):

| What | Result |
|---|---|
| First backup / the next ones | 20 s / 2.4 to 2.6 s, 208 KB written for a small change, 69 MB of memory at most |
| The versions of one file, then one old version | 1.6 s, then under 1 s |
| Full restore | 17 s; identical to the source but for what the exclusions leave out |
| The same backup in a folder, a second folder and an S3 server | `restic copy` about 2 s each; the restore is identical from the three |
| Destination missing (0.20) | exit 10, nothing written |
| Wrong key (0.20) | exit 12 |
| Repository in use (0.20) | exit 11; a lock left by a killed run does not stop a backup, it stops a prune until `unlock` |
| Disk full | exit 1, "no space left on device"; the earlier backups stay readable |
| Interrupted | exit 130, no lock left; the next run goes on |

Not verified: a real external disk unplugged in the middle, a real cloud server, a home of several hundred GB, a real Grassfield
session. They need the owner's machine (`docs/specs/backup.md`, "Not verified").

## Decision

### 1. restic, from Arch's `extra`

`grassfield-desktop` depends on `restic`. It gives what the decision asks for without a line of storage code of ours:
encryption before anything leaves the computer, deduplication, several kinds of destinations in one format, copies between them,
partial and full restores, and verification. The format is documented and one static program reads it, so a backup outlives
Grassfield: the recovery sheet says how to open it without us.

Rejected:

| Option | Why not |
|---|---|
| btrfs snapshots of `/home`, `btrfs send` | instant and cheap, but root for every step, the same disk or a btrfs disk only, no server, no encryption of its own; Omarchy removed its own hourly snapshots because they held more than 100 GB of deleted files |
| Borg | as good on a disk or over SSH; no S3 |
| rsync with hard links | no encryption; a file system that has hard links; no server without a shell |
| Our own format | never for people's only copy of their files |
| Déjà Dup, installed on demand and opened from Settings (what 1.0.0-rc16 had first, Q-117) | restic too, and kept up by others; but off until the person turns it on, once a day at the soonest, one place at a time, no S3, and no previous versions in Files. Grassfield could not say when the last backup was made. Asked to choose, the owner answered on 2026-12-26: "On prend le meilleur de chacun" (take the best of each). One interface stays, this one, and what Déjà Dup does better is added to it. An installed Déjà Dup is left alone, with its backups and its schedule |

### 2. One program, `grassfield-backup`, and no daemon

`apps/backup/` builds `/usr/lib/grassfield/grassfield-backup` (C++17, Qt Core and D-Bus, libsecret). It is the only program that
starts restic and the only writer of `backup.json`. Settings and Files run it with a verb and read JSON; they never build a
restic command. It runs as the person, never as root.

- A systemd user timer, `grassfield-backup.timer` (hourly, `Persistent`, a random delay of 10 minutes at most), started by the
  Grassfield session's autostart like the other session units, starts one oneshot service. A timer and a oneshot are not a
  daemon: nothing stays in memory between two backups (cahier § 5.8 keeps one daemon, the menu bridge).
- The service is named `app-org.grassfield.Settings@backup.service`: the In Progress host tells who publishes from the unit's name
  (ADR-0052 D2), so a plain `grassfield-backup.service` would be refused there. It is a plain file with that exact name, never a template:
  a template would collide with the transient `app-org.grassfield.Settings@<id>.service` units that launchers create.
- A restore that Settings asks for runs in `app-org.grassfield.Settings@restore.service`, so closing Settings does not stop it.
- Both run in `background.slice` at an idle disk priority (P1).

### 3. Destinations

Four kinds, one or several at once:

| Kind | Where | Found again by |
|---|---|---|
| `folder` | a folder on this computer or on a mounted share | its path and the file system's identifier |
| `disk` | an external disk | the file system's identifier (UUID) and the folder on it, wherever it is mounted |
| `s3` | an S3-compatible server | its address |
| `sftp` | a computer reached over SSH with a key | its address |

- A destination is used only when its repository is there and has the identifier recorded at set-up. A disk that is not
  connected is skipped and waited for; its empty mount point is never written to. Grassfield never formats a disk.
- A folder on the home's own file system protects against a deleted or damaged file, not against the loss of the disk:
  Settings says so.
- **Order.** The first destination of this computer that is present (folder, then disk) gets the backup. The others get a copy
  of the backups they miss (`restic copy`), so a disk that comes back after a week receives the week. With no local destination
  present, each server is backed up to directly.
- SMB: restic has no SMB destination. A share that the system has mounted works as a `folder`. `rclone` would add it, and the
  consumer clouds with it, as one more dependency and one more place that keeps passwords: not now.

### 4. The key

- One key per computer, made by `grassfield-backup` from the system's random source: 30 characters of a 32-character alphabet
  without I, L, O and U, in six groups (150 bits). Every destination set up here uses it.
- It is kept in the Vault (Secret Service, through libsecret, whose session is encrypted), one item per destination, with the
  server's identifiers. It is never in an argument, an environment variable that we set, a log, `backup.json` or a file, except
  the recovery sheet. restic reads it from a pipe. The S3 identifiers are the one exception: restic reads them only from its
  own environment.
- **The recovery sheet is mandatory.** The first automatic backup waits until the sheet has been saved. The program writes the
  file itself (0600), so the key never goes through Settings. When the chosen place is on the home's disk, Settings asks for
  another copy elsewhere.
- Losing both the Vault and the sheet loses the backups. Settings says it before the sheet is saved. There is no other way in,
  and no copy of the key is sent anywhere.
- Connecting to an existing backup asks for its key, which Settings passes to the program on its standard input and clears at
  once.

### 5. What is saved, and how long

The home folder, one file system only. Left out: caches (`~/.cache`, folders tagged `CACHEDIR.TAG`), the Trash, the destinations
themselves, unfinished restores, and the folders the person adds. Kept per destination: everything of
the last 24 hours (two backups of one hour both stay: the second is often a "Back Up Now" before something risky), then 24
hourly, 7 daily, 5 weekly and 12 monthly ones. Space is given back once a day on this computer's destinations and once a week on
servers; a full destination is tidied at once and the backup tried again, and a backup that is kept is never removed to make
room. Each destination is verified once a month.

A run waits, without an error, when the battery is under 25 % and not charging, or for the servers when the connection is
metered. "Back Up Now" does not wait.

### 6. A restore never loses the current version

- One item, "Restore Beside" (the default): the old version gets a name of its own beside the current one.
- One item, "Replace": the current one goes to the Trash first. If the Trash refuses it, nothing is replaced.
- Everything, "In a new folder" (the default), or "In their place": files that are missing come back, and files that differ are
  first moved, with their path, to a folder of the home named after the restore. restic then runs with `--overwrite never`.
- In place, the Vault's own files and the state of the backups are left alone: the running Vault would overwrite the first, and
  an older version of the second would forget the destinations.

### 7. When Omarchy has its own backup

Omarchy's repository holds a plan for a restic backup (`plans/backup.md` at ed8a3fcb), not shipped. The two would not disturb each
other (separate repositories), but would do the work twice. The day it ships, Settings must see it and offer one of the two;
nothing can be detected today, and this ADR is amended then.

## Consequences

- One more dependency, `restic` (`extra/restic` 0.20.0-1 on 2026-12-26), and libsecret, which the prompter already needs, for a second program.
- `docs/specs/settings.md` no longer lists backups as out of scope.
- New persisted files: `backup.json` (state), `backup-progress.json` and the requests of a run (runtime): ADR-0020's table.
- The rescue key and the restore during an installation belong to the Grassfield image, which is not in this repository
  (ADR-0045 OC-15). What this ADR guarantees for it: a repository opens with the key of the sheet and restic alone.
