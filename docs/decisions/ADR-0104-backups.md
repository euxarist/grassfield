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

Seven kinds, one or several at once (the last three go through rclone, section 8):

| Kind | Where | Found again by |
|---|---|---|
| `folder` | a folder on this computer or on a mounted share | its path and the file system's identifier |
| `disk` | an external disk | the file system's identifier (UUID) and the folder on it, wherever it is mounted |
| `s3` | an S3-compatible server | its address |
| `sftp` | a computer reached over SSH with a key | its address |
| `smb` | a folder that a Windows computer or a network drive shares | its address |
| `webdav` | a WebDAV server: Nextcloud and others | its address |
| `rclone` | a cloud already set up in the person's own rclone, Google Drive or OneDrive for example | its name there |

- A destination is used only when its repository is there and has the identifier recorded at set-up. A disk that is not
  connected is skipped and waited for; its empty mount point is never written to. Grassfield never formats a disk.
- A folder on the home's own file system protects against a deleted or damaged file, not against the loss of the disk:
  Settings says so.
- **Order.** The first destination of this computer that is present (folder, then disk) gets the backup. The others get a copy
  of the backups they miss (`restic copy`), so a disk that comes back after a week receives the week. With no local destination
  present, each server is backed up to directly. When the source of the copies is damaged, it is marked so, the others are backed up
  to directly, and it is read whole at the next verification.
- A place counts as backed up when its newest backup is really there: the list is read again after each write, whatever restic answered.
  A date in the future (a clock that was wrong) is not believed, in the state or in a backup. Each place has its own warning.
- **Several computers in one place.** Each computer and account has an identifier of 64 random bits, made at the first backup and kept in
  `backup.json`; it is a tag of each of its backups. Forgetting, copying and "the newest" only look at the backups of that identifier: two
  computers of one name do not remove each other's. The lists show the others too, with their computer's name. `backup.json` also keeps a
  mark of the computer (an HMAC of a name of ours keyed with `/etc/machine-id`, as `sd_id128_get_machine_app_specific()` does): in a home that
  was copied to another computer the mark differs, and that computer makes its own identifier. A disk cloned with its `/etc/machine-id` is not covered.
- **Locks.** restic takes away the lock of a process that it cannot find, which may be that of another account or of another computer of
  the same name. So `grassfield-backup` never lets it judge: before it removes, tidies or verifies, every lock of the place must be more
  than 30 minutes old (restic renews its own every 5), by its content and, on this computer's places, by its file. Else that step waits for
  the next run. On a folder or a disk exactly these files are then removed; on a server, `restic unlock`. "Old" is
  what a clock says, and this computer's may be wrong: a lock that was taken away stops every removal and verification for 10 minutes, counted
  by the time since the computer started, which nobody sets. A program at work has written its lock again by then. When it was an exclusive
  lock (another program was removing things), a new backup waits too: it could count on data that is just going.
  A lock dated more than an hour ahead, or damaged, or empty, has no date: its file's counts, and on a server it is old when the same one
  is there half an hour after it was first seen, since a program at work writes a new one, of another name, every five minutes. A lock that
  could not be read for another reason is never judged. `restic unlock` leaves damaged ones on a server: `--remove-all` follows only when a
  second look finds nothing there but the locks already judged, and a new backup then waits the 10 minutes in any case. One dated
  ahead goes in that way at the next tidying, which it would stop for good. One that is damaged goes when restic had refused to work, or with
  another one: when restic passes it, it is an empty file, left by an upload that ended too soon, and it stays there.
- An S3 or WebDAV server without encryption (`http://`) is refused until the person accepts it, for that address. SSH is given neither agent nor port
  forwarding.
- A share that the system has mounted also works as a `folder`.

### 4. The key

- One key per computer, made by `grassfield-backup` from the system's random source: 30 characters of a 32-character alphabet
  without I, L, O and U, in six groups (150 bits). Every destination set up here uses it. A repository that another program made keeps
  its own password, which opens that one only.
- It is kept in the Vault (Secret Service, through libsecret, whose session is encrypted), one item per destination, with the
  server's identifiers. It is never in an argument, an environment variable that we set, a log, `backup.json` or a file, except
  the recovery sheet. restic reads it from a pipe. The accounts of the servers are the one exception: restic reads the S3
  identifiers, and rclone the account of a share or a WebDAV server, only from their own environment.
  The folders left out and the items asked for reach restic through a descriptor too, not in its arguments. Neither
  program leaves a core file, wherever it is started.
- **The recovery sheet is mandatory.** The first automatic backup waits until the sheet has been saved. The program writes the
  file itself (0600), so the key never goes through Settings. It is refused where the backups are (it would be lost with them, or
  give their key to whoever takes the disk). When the chosen place is on the home's disk, Settings asks for another copy elsewhere. It says what else a server asks for, without giving it, and it is never written
  over a file that holds a key it does not have: that sheet may be the only way to other backups.
- Losing both the Vault and the sheet loses the backups. Settings says it before the sheet is saved. There is no other way in,
  and no copy of the key is sent anywhere.
- Connecting to an existing backup asks for its key, which Settings passes to the program on its standard input. The key is copied from a
  paper: its field hides it, since it may be a password of the person's own, until "Show the key", and keeps it when it is refused; it is cleared when the sheet closes. The passwords and the keys of the servers
  are cleared at once.
- When the Vault has lost the key of a destination in the list, the same way gives it back, once the key has opened that destination's own
  repository.

### 5. What is saved, and how long

The home folder, one file system only. Left out: caches (`~/.cache`, folders tagged `CACHEDIR.TAG`), the Trash, the destinations
themselves, unfinished restores, and the folders the person adds. Kept per destination: everything of
the last 24 hours (two backups of one hour both stay: the second is often a "Back Up Now" before something risky), then 24
hourly, 7 daily, 5 weekly and 12 monthly ones. Space is given back once a day on this computer's destinations and once a week on
servers; a full destination is tidied at once and the backup tried again, and a backup that is kept is never removed to make
room. Each destination is verified once a month.

The person may choose to keep **everything, until the space runs out** (Déjà Dup's choice, taken from it). Nothing is then removed
as long as there is room. Going back to the year removes the older ones at the next backup: Settings says how many, and asks. When a place is full, its oldest quarter of this computer's backups goes, and so on until the new one fits.
The newest backup never goes, nor another computer's. Before the first one goes, two sizes are compared:
- **What the removal would free**, by restic's own count, a removal on trial: the size of the old backups says more than they free (restic
  keeps together what it wrote together).
- **What the new backup needs beside the newest one alone.** For a copy, the place it comes from holds both and says it exactly. For the
  home, restic's trial counts as there what any old backup holds; so the files that it would not send, or not whole, are looked for in the
  list of the newest one, by their size and the date of their last change (a file that moves keeps both), or by their path when only a part
  changed. The others are counted too, for what they take on the disk (the holes of a virtual machine's disk are nothing): they would go with
  the old backups. A copy from a place that has given up the newest backup of the full one is counted like the home, with the backups made
  since on top.

When that would not be enough, or cannot be counted, nothing is removed and the place is said to be full.

The second size is an estimate. It is too high for files that compress well, that were copied, or that only have another date: the place is then
said to be full, and nothing is lost. It is too low for two different files of one size and one date, and for a file that is as it was long
ago but for a part. So it is made again after each quarter, and a wrong one has a firm limit, whatever its reason:
- When the room it asked for is there and the new backup still does not fit, nothing more goes.
- A place that gave up backups for a count that proved wrong gives up no more, until a backup works there or the person changes what
  is saved or kept. A run that stopped before the counted room was there (it removes a quarter eight times at most) leaves the rest to the
  next one.

A run waits, without an error, when the battery is under 25 % and not charging, or for the servers when the connection is
metered. "Back Up Now" does not wait.

### 6. A restore never loses the current version

- One item, "Restore Beside" (the default): the old version gets a name of its own beside the current one.
- One item, "Replace": the current one goes to the Trash first. If the Trash refuses it, nothing is replaced; if the older one cannot take
  its place after that, the current one comes back from the Trash.
- Everything, "In a new folder" (the default), or "In their place": files that are missing come back, and those that differ change
  places with today's, which goes with its path to a folder of the home named after the restore.
- **restic never writes among the person's files.** It restores into a hidden folder of the home (`.grassfield-restore-…`, 0700). Only when
  it is done are the items moved, one by one, each with one `renameat2` (`placing.h`): `RENAME_NOREPLACE` where nothing is,
  `RENAME_EXCHANGE` with today's version where something is. So a file is at any moment the one of today or the older one, whole. The
  folder where the replaced ones go is written in `backup.json` before the first move. Folders that exist keep their rights.
- An item that holds something to leave alone (the Vault's files, the state of the backups, a place in the home) is never replaced as a
  whole, also when a folder became a link or a link a folder: the running Vault would overwrite the first, an older version of the second
  would forget the destinations, and the third is the backup itself. A folder that is a link to a folder now is left as it is.
- Past 5000 items restic is given the folders that hold them. What else it then brings stays in the hidden folder: `placing.h` gets the
  chosen items and moves nothing else.
- Files lose set-user-ID and set-group-ID in the hidden folder, before they go to their place: they were perhaps another account's, and they
  are now the person's. Folders keep set-group-ID.
- What restic could not read, and what was left alone for the reasons above, is listed by name (Settings), and the rest comes back.

### 7. When Omarchy has its own backup

Omarchy's repository holds a plan for a restic backup (`plans/backup.md` at ed8a3fcb), not shipped. The two would not disturb each
other (separate repositories), but would do the work twice. The day it ships, Settings must see it and offer one of the two;
nothing can be detected today, and this ADR is amended then.

### 8. Places through rclone

restic has no SMB, WebDAV, Google Drive or OneDrive of its own. It has a backend that starts `rclone serve restic --stdio` as its
child and speaks to it through pipes. That gives these places with the same format, the same key and the same code as the others.

- **rclone is optional** (`optdepends`; 112 MB installed on 2026-12-26). Without it, these places say so and Settings offers to
  install it as it installs its other optional parts: Omarchy's `omarchy-pkg-add rclone` in its terminal, behind the sheet that
  says why. No new way to root.
- **The secrets.** The password of a share or a WebDAV server is in the Vault, with the key. For rclone it is in the environment
  of that one restic and its rclone (`RCLONE_CONFIG_GRASSFIELD_*`), never in an argument, a file, a log or `backup.json`. rclone
  wants it "obscured", a form of its own that protects nothing: `rclone obscure -` makes it, through pipes. For these places rclone
  reads no settings file at all (`RCLONE_CONFIG=/dev/null`), and no `RCLONE_*` variable of the session reaches it.
- **What a person or a server writes is never an option.** The remote is always our own fixed name for a share or a WebDAV server, so
  its address, account and domain are values of the environment, not words of a command. A cloud's name must be one that rclone gives
  (letters, digits, `_ . + @ -` and spaces, never first a dash, a colon or a slash), so it cannot be an option, a folder of this
  computer or a remote made on the spot (`:type,option=…:`). Folders keep the rule of the other servers. `rclone.program` is a fixed
  path, `rclone.args` is never given.
- **Encryption on the way.** Certificates are checked, and nothing here can turn that off. A WebDAV address in `http://` would show the
  account's password to the network: it is refused until the person accepts it in the sheet, which says so. The backups themselves are
  encrypted whatever the way.
- **A cloud of the person's own rclone** keeps its account in rclone's own settings, which Grassfield reads the names of and never
  writes. When these settings are locked with a password, an automatic backup cannot use them: said so, not worked around.
- rclone tries a request three times and waits 15 s for a connection; restic tries again above that. For every server, a run
  gives up five minutes after rclone first says that nobody answers (at once when nothing listens there, after a quarter of an hour when the
  server is only silent), or after a quarter of a minute of refusals (`docs/specs/backup.md` BK26): the next place has its turn.

**Next step, not in this version: "Sign in with Google" and "Sign in with Microsoft".** Without them, Drive and OneDrive ask for
`rclone config` in a terminal. A button needs an application registered with each company in the owner's name. rclone's own Google
identifier is being retired and stops working during 2026 (https://rclone.org/drive/#making-your-own-client-id), and another program's
identifier is not ours to use. What the owner has to register:

| | Google | Microsoft |
|---|---|---|
| Where | Google Cloud console: a project "Grassfield", with the Google Drive API enabled | Microsoft Entra admin centre: App registrations, New registration |
| What people see | the consent screen: the name, the logo, a support address, the home page and the privacy policy on a domain the owner has proved to be his (Search Console), audience External | the name, the logo, the home page and the privacy policy (Branding) |
| Rights | one scope, `https://www.googleapis.com/auth/drive.file`: only the files Grassfield makes. It is not a sensitive scope, so there is no security audit, only the check of the name and the domain | delegated Microsoft Graph rights `Files.ReadWrite.AppFolder` and `offline_access`: the app's own folder; whether rclone can work with so little is to be checked first |
| Kind of application | an OAuth client of type "Desktop app" | accounts "in any organizational directory and personal Microsoft accounts"; platform "Mobile and desktop applications" with the redirect `http://localhost`; public client flows allowed, no secret |
| Before people use it | publishing status "In production": in "Testing", a sign-in ends after 7 days and only listed people can use it | nothing; the publisher's verification takes away a warning in companies |
| What comes back | a client identifier and its secret, which Google does not treat as confidential for a desktop application | an application (client) identifier |

With `drive.file`, files belong to the identifier that made them: changing it later hides them from Grassfield. They stay visible on
the Drive site, from which the folder can be downloaded and opened with the recovery sheet.

### 9. No lock-in

A place holds an ordinary restic repository, both ways:

- **Ours elsewhere.** restic opens it with the key of the sheet (the sheet gives the command). So does Déjà Dup 50.2, checked on 2026-12-26 in a
  container: "Restore From a Previous Backup…", the folder "Grassfield Backups", the recovery key; it lists the backups and marks them "external".
  It shows their files through `restic mount`; the container has no FUSE, so that last step was checked with the command that it runs, outside
  its window. The sheet says so in one sentence.
- **Others' here.** "Use Existing Backups…" takes a repository made by Déjà Dup or by restic itself, with its password as it was typed there: its
  backups are listed with their computer's name, give Previous Versions and full restores, and are never counted, copied or removed.
  A backup of several folders is read from the folder that holds them all.

## Consequences

- One more dependency, `restic` (`extra/restic` 0.20.0-1 on 2026-12-26), and libsecret, which the prompter already needs, for a second program.
- `docs/specs/settings.md` no longer lists backups as out of scope.
- New persisted files: `backup.json` (state), `backup-progress.json` and the requests of a run (runtime): ADR-0020's table.
- A restore needs, on the home's disk, the room of what it brings back; what it replaces stays until the person throws the folder away.
- A place that an earlier version of this work wrote (before the identifier; never released) shows its backups as another computer's: they
  are listed and restored, and never removed.
- The rescue key and the restore during an installation belong to the Grassfield image, which is not in this repository
  (ADR-0045 OC-15). What this ADR guarantees for it: a repository opens with the key of the sheet and restic alone.
