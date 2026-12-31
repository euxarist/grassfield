# Backups spec · apps-engineer · owner decisions Q-129 and Q-130 (2026-12-26)
Decision records: `docs/decisions/ADR-0104-backups.md` (the home folder, restic, no root) and `ADR-0105-system-snapshots.md` (the
system's snapshots, root). In the interface: « Sauvegardes » / "Backups", « Versions précédentes… » / "Previous Versions…", « Fiche de
récupération » / "Recovery sheet", « Instantanés du système » / "System Snapshots". Code: `apps/backup/` (`grassfield-backup`), Settings
(`BackupsPage.qml` and its sheets), Files (`VersionsWindow.qml`), `packaging/pacman/grassfield-snapshot-helper`.

**R12:** the key's handling (ADR-0104 section 4) and the root helper (ADR-0105) need the dedicated security review before release.

## What it is
| | Backups | System snapshots |
|---|---|---|
| Hold | the home folder | the system (`/`), without the home |
| Where | one or several places the person chooses | this computer's own disk |
| Protect against | a file deleted or damaged; the loss of the disk or of the computer, when the place is elsewhere | an update that went wrong |
| Without a connection | yes, from a folder or a disk | yes |
| Right | the person's own | an administrator's |

## The program
`grassfield-backup VERB` answers one JSON object on its standard output: `{"ok": true, …}` or `{"ok": false, "reason": "…"}`.
What must not be seen in a list of processes comes on its standard input.

| Verb | For | Does |
|---|---|---|
| `state` | Settings, Files | what is set up, where each place is now, the last results, the next run, a run's progress; this computer's name (`host`), the other disks and volumes in the home (`mounts`), the recovery sheet's file while one that was saved or used is on the home's disk (`sheetHere`), whether the last one was saved elsewhere (`sheetAway`) and whether it is older than what it is for (`sheetOlder`); starts no restic |
| `setup` (stdin) | Settings | a place: `{kind: folder \| s3 \| sftp \| smb \| webdav \| rclone, name, path \| endpoint, bucket, region, accessKey, secretKey, plain? \| host, port, user, folder, key?, sheet?, connect?}`; `smb`: `host` (an address, `smb://server/share/folder`), `user`, `password`; `webdav`: `endpoint`, `user`, `password`; `rclone`: `remote`; `plain`: `http://` is accepted |
| `remove ID` | Settings | forgets a place; its backups stay there |
| `sheet FILE` | Settings | writes the recovery sheet, never over one that holds a key it does not write |
| `set` (stdin) | Settings | `{automatic, pauseHours, excludes, keep: year \| all}` |
| `older` | Settings | how many backups "One year" would remove, by a removal on trial, and the places that could not be asked (`unknown`) |
| `repair` | Settings | puts a `backup.json` that cannot be read aside (`backup-damaged-….json`, beside it), so that the places can be set up again; refused when it can be read |
| `clouds` | Settings | the clouds of the person's own rclone: their names and types |
| `now`, `stop` | Settings | starts, stops the unit |
| `snapshots ID` | Settings | a place's backups, newest first; `own`: made by this account of this computer, else `host` says whose, and `owner` tells two computers of one name apart |
| `restore` (stdin) | Settings | `{destination, snapshot, mode: new \| place, items}`: starts the restore's unit |
| `versions PATH` | Files | the different versions of an item, each with the places that have it; `from`: the other computer, when no backup of this one has it |
| `list ID SNAPSHOT PATH` | Files | what a folder held |
| `fetch ID SNAPSHOT PATH` | Files | takes a version out to look at it (cache, one day) |
| `put` (stdin) | Files | `{destination, snapshot, path, target, taken, mode: beside \| replace}` |
| `run [--scheduled]`, `run-restore` | the units | the work |

Reasons, which Settings and Files turn into sentences: `absent` (the disk is not connected), `missing` (the place is there, not the backups),
`other` (another repository there), `none` (no backups there), `needsKey`, `key`, `vault` (locked, or without the key), `sheet` (not a recovery sheet), `nosheet` (not saved yet), `othersheet` (the file holds other keys),
`offline`, `login`, `hostkey`, `metered`, `full` (the place), `homefull` (this computer's disk), `readonly`, `busy`, `occupied`, `already`, `outside`, `trash`,
`kept` (the Vault, the settings of the backups or a place would be replaced), `onplace` (a sheet with the backups), `plain` (no encryption, not accepted),
`stopped`, `timeout` (the run reached its time limit, BK30), `interrupted` (killed, or the computer stopped), `program` (restic is not installed), `unit`, `state` (`backup.json` damaged or of a later version), `address`, `bucket`, `user`, `port`, `folder`, `share` (no such
shared folder), `cloud` (rclone has no such cloud), `certificate` (nobody vouches for the server), `rclone` (not installed), `locked` (rclone's
settings ask for a password), `request`, `failed`.

## Requirements
Setting up
- BK1. A folder picked by the person gets a folder "Grassfield Backups"; one that already holds backups is used as it is. A folder of
  that name with other files in it is refused. Nothing is ever formatted.
- BK2. A disk is known by its file system's identifier and the folder on it, wherever it is mounted. A place is used only when
  its repository answers with the key and has the identifier recorded at set-up.
- BK3. The first place makes the key. The next ones take the same key, so one sheet opens them all. The password of another program's
  backups opens these only: a new place beside them gets a key of ours, whose sheet is asked for. A place set up before keeps the key it has.
- BK4. No automatic backup before the recovery sheet is saved. The program writes it, readable by the person only; its key is in
  no other file. The sheet is the one text of Grassfield that names restic and its commands (an exception to
  `docs/design-system.md` section 13): it must work without Grassfield. Settings names S3, SSH, WebDAV and rclone where the fields need
  them: a provider's page uses these words, and there are no others.
  The sheet is refused in a place, and on a disk that is one (`onplace`): another folder is asked for. It never takes the place of a file that
  holds a key it does not write, that names a place it does not name, or that was changed by hand and no longer reads as a sheet does (`othersheet`): Settings proposes a name with this computer's name and the date, then the same with a number.
  Its restic command names this account of this computer (`--tag`), and a line says how to list the others. Under the keys it says what each
  server or cloud asks for as well (its password, its keys, the sign-in), which is not on it. While it is on the disk of the home, Settings says
  where, and that it would be lost with the files; once another is saved elsewhere, that this one still gives the key to whoever reads the files.
  Settings never says to delete a sheet without copying it elsewhere first: it may hold the only key of a place that was removed, and the program does not try to tell.
  A sheet that was saved before one of the places, or before this computer had its present identifier (it was set up again), does not name that
  place, nor hold its password when another program made its backups, or gives the command for the older ones: Settings asks to save it again (`sheetOlder`), before all that is said of
  where it is and before that place is removed, and no backup waits for it. It is written whole or not at all, on a USB key too: the one it takes the place of may be the only one. A place whose sheet is not saved has the reason `nosheet`; the others go on, and "Back Up Now"
  asks for the sheet when no place has it.
- BK5. "Use Existing Backups…" takes the key typed (case, spaces and dashes do not matter; O reads as 0, I and L as 1) or the sheet
  itself. It also opens what restic or Déjà Dup made there, with the password given to them: listed, read and restored, never removed. And
  Déjà Dup opens what Grassfield made, with the key of the sheet (ADR-0104 section 9, checked with Déjà Dup 50.2). Each key of the sheet is
  tried, and what is typed is tried as our key, then as it is. The field hides it, since it may be a password of the person's own, until
  "Show the key"; it stays when it is refused.
- BK28. A place in the list whose key the Vault no longer has gets it back the same way: "Use Existing Backups…", the place, its sheet. The key
  goes into the Vault only once it has opened this place's own backups; its settings and its backups stay. With its key there, it is `already` in the list.
- BK29. When `backup.json` cannot be read, no backup is made: one notification, and Settings says it with "Set Up Again…" (`repair`), then
  "Use Existing Backups…". The backups and the keys in the Vault stay where they are; the folders left out are to be chosen again, which the
  row says. The program never writes a file that it would refuse to read: the names it keeps are cut to 512 characters, by the middle.

- BK24. A shared folder, a WebDAV server and a cloud of the person's own rclone go through rclone, an optional package (ADR-0104 section
  8). Without it, the sheet says so and "Install rclone…" opens the terminal set-up. An address is taken however people have it
  (`smb://server/share`, `\\server\share`, `davs://…`); folders after the share are kept.
- BK25. An address without encryption (`http://`) shows the account's password to the network: the sheet says so and waits for its switch.
  A certificate that cannot be checked is a refusal, with no way around it.

Backing up
- BK6. Every hour in the Grassfield session, up to 10 minutes late, made up for after a time off.
- BK7. A scheduled run waits when the battery is under 25 % and discharging, while paused, and for servers on a metered connection.
  "Back Up Now" does not.
- BK8. The first folder or disk present gets the backup, and the other places the backups they miss. Without one, each server is
  backed up to. When the first one turns out damaged, the others are backed up to directly, and Settings says it is damaged until a whole
  verification (at the next run) finds nothing. "Last backup" of a place is a backup that was read back in its list. Damage, found there or by
  the monthly verification, is told once in a notification; the pane's first line and the place's row say it before any date. A failure is
  called damage only when the place is still there and answers after it: a disk pulled out while it is read fails the same way. A server's
  failed verification is made a second time first. Else the verification is made at the next run.
- BK9. Left out: `~/.cache`, folders tagged as caches, the Trash, sandboxed apps' caches, the places themselves, other file
  systems, unfinished restores, and the folders the person adds. The other disks that open inside the home are named in "Folders left out"
  (from `/proc/self/mountinfo`; a second way to a folder of the same disk is not one), and so are the separate volumes of btrfs, which restic takes
  for other file systems (asked of the system, `BTRFS_IOC_GET_SUBVOL_ROOTREF`), but for those of the Trash and the volumes of the containers' storage (`~/.local/share/containers/storage/btrfs`). The files that a backup could not read are counted beside
  its date, and named in the place's sheet (the first 5 of the 100 kept).
- BK10. Kept per place: everything of the last day, then 24 hourly, 7 daily, 5 weekly and 12 monthly, and the first one of all until there
  are that many. Or everything, when the person chooses "Everything, until the space runs out". Going back
  to one year asks first, with the number of backups that will go (`older`). Only this account's own backups are counted and removed: each has a tag with an identifier made once, kept in
  `backup.json`. Two computers of one name can share a place. The backups of another one, of an earlier installation, or of this program
  before it had the identifier, or of another program (restic itself, Déjà Dup), are listed ("from “moss”"), restored like the others, and never removed here. A home copied to a
  second computer makes an identifier of its own there: `backup.json` also names the computer that wrote it, by a value made from
  `/etc/machine-id`. Not covered: a disk cloned whole, `/etc/machine-id` with it, whose two copies count as one.
- BK26. A server that goes away during a backup has time to come back: five minutes when the network says that it is not there, about twenty
  when it only falls silent (rclone says nothing of that for a quarter of an hour). Then it is `offline`, the other places have their turn,
  and the next run goes on; what restic had not yet written in its lists there is sent again. One that refuses (full, the password, the share) is told after a quarter of a minute of refusals.
  Stop ends a run within 20 seconds, the server there or not.
- BK11. A full place is tidied (the remains of a failed backup, what is no longer kept) and tried once more. No kept backup is ever
  removed to make room, unless everything is kept: then this account's oldest go first, a quarter at a time, never the newest, and none at
  all when that could not be enough. What it could free is restic's own count (a removal on trial), not the size of the backups; a disk's
  free space is added, and for a server what the failed backup had sent stands for it. What the new backup needs is counted beside the
  newest one alone: a file that is back in the home, and that only older ones hold, would have to be sent again. The newest one holds a file
  when it has one of that size and date, or when a part of it changed. The need is never less than what the backup that did not fit had room
  for, and is counted again after each removal. A count that cannot be had: nothing goes. When the room that was counted is there and the
  backup still does not fit, nothing more goes; and a place that gave up backups for a count that proved
  wrong gives up no more (`gaveUp` in `backup.json`) before a backup works there or the person changes what is saved or kept. A run removes a
  quarter eight times at most, and the next one goes on. A file that a killed backup was writing goes a day later. A full place's sheet
  advises only what can help there: keeping less when everything is kept, and never for the backups that this computer did not make, which it counts.
- BK12. A place of this computer is tidied once a day, a server once a week. Each is verified once a month: all of its lists, and 5 %
  of the data of a folder or a disk. One that does not end (stopped, out of memory) says nothing of the place: a line in the journal, and the next run tries
  again. All three wait while a lock of the last 30 minutes is there: another computer is at work.
  An older lock is taken away, and then they wait 10 minutes at least, which puts them in a later run: only a clock said that it was old, and
  a program at work writes its lock again within 5. After the lock of a program that was removing things, the backup waits as long (`busy`).
  A date more than an hour ahead says nothing, nor does a damaged or empty lock: the date of the lock's file decides, and without one
  (a server), the same lock seen again 30 minutes later. Such a lock never stops a place for good. One that cannot be read stays, and so
  does an empty one on a server: restic passes it, and could only remove it with all the others.
- BK13. After 10 seconds the backup shows in In Progress with Stop. A stop leaves what is saved valid and no lock.
- BK14. No backup in a place for 7 days: one notification that names it, not another before a backup works there again.
- BK30. A run has a time limit of twelve hours (stability audit 2026-12-30, ST-B09: one that hung kept its unit active, and the timer starts
  nothing while it is, so every later backup was lost without a word). At the limit the program stops restic as a stop does (BK13: what is
  saved stays valid, no lock), writes `timeout` as the result of the place it was writing to (a failure: the place shows "The last backup did
  not work" with "It took too long and was stopped. The next backup goes on from what is saved.", and BK14 counts from then), leaves the
  places after it for the next run, and ends as a failure. A first backup larger than twelve hours carry is made over several runs. The unit
  has its own limit half an hour later (`TimeoutStartSec=12h 30min`), for a program that cannot end by itself; a restore has none.

Getting back
- BK15. A file's versions are the ones that differ by date or size. A folder has one per backup.
- BK27. Accepted: while Previous Versions searches or gets a version, its path is in restic's arguments, which other accounts of this computer
  can read (`ps`). No key, no contents, and nothing of the folders left out or of a full restore's choice. restic takes that path no other way.
- BK16. "Restore Beside" names the version after its backup's date and never writes over anything. "Replace" moves the current one
  to the Trash first; when that fails nothing changes. The last step is a rename: whole or not at all.
- BK17. A full restore goes into a new folder of the home by default. In place, missing files come back, and what differs goes, with
  its path, to a folder "Replaced by a restore (date)". Everything is first read into a hidden folder of the home; then each item takes its
  place with one rename. After a stop, a failure, a power cut or a full disk every file is whole, today's or the older one, and Settings names
  the folder where the replaced ones are. A folder that exists keeps its rights. The hidden folder of an interrupted restore goes a day later.
  Before a restore in place, Settings says to close the apps, and to log out afterwards: one that stays open goes on with the files that
  were set aside. When several computers have backups in the place, no backup is chosen in advance, and those of one name have a number each.
- BK18. In place, the Vault's files, `backup.json` and the places in the home are left alone, whatever holds them has become since. A folder
  that is a link to a folder now is left as it is, and what is on another disk. Files that are not in the backup stay. Only what was chosen changes. A program that
  ran as its owner (set-user-ID, set-group-ID) comes back without that right, here, in a new folder and from Files. The items that did
  not come back are counted in a notification and named in Settings (the first 100); the others come back all the same.

System snapshots (ADR-0105)
- BK19. One sheet, opened from General > Updates (Go back after a bad update) and from General > Backups, only where snapper has a
  configuration for the system. The list, a new one and "Cancel…" ask for an administrator's password, kept for a few minutes;
  "Start From It…" asks for it each time. Each is behind a button that ends in "…". A closed password dialog
  says nothing. The sheet says that a snapshot holds none of the person's files and is not a backup.
- BK20. The list is newest first: the date, and "Omarchy 4.5.0" (made before that version was replaced), "Made in Settings", or the
  description as it is. A new one counts among those Omarchy keeps (five): the oldest leaves, and the sheet says so.
- BK21. "Start From It…" is only on a snapshot the computer can start from now: systemd-boot, an entry that Omarchy published, its file on
  the start-up partition. It is confirmed, then the next start is prepared, once, and the session ends as with Restart…; an application
  that holds the restart back leaves the next start prepared: the list says "Used by the next start", with "Cancel…". With Limine, the sheet says to choose the snapshot in the start-up menu.
- BK22. While the computer runs from a snapshot (`/proc/cmdline`), both panes say that changes to the system are not kept, and offer
  "Restore This System…" (`SnapshotNote.qml`): Omarchy's `omarchy-snapshot restore` in its terminal, behind the sheet that says why.
- BK23. The root program is `packaging/pacman/grassfield-snapshot-helper`: `list`, `create`, `boot N`, `cancel`, nothing else. Its answer is JSON.
  `create` is refused while software is being installed or removed (pacman's lock, or the lock of the Store's and grassland's root programs): the
  sheet says to try again when it is over, and what to type when nothing is (`grassland doctor` offers to remove a lock that an installation cut short left).
  A dev session runs none of them; `GRASSFIELD_SNAPSHOT_FIXTURE` is then the list's answer.

## Without a connection, without the disk
| Place | Offline | Disk not connected |
|---|---|---|
| Folder on this computer | everything works | everything works |
| External disk | everything works | waits; the versions of the other places are shown |
| Server | waits; its versions are not shown, which the window says | works |

## Tests
- `tests/unit/backup/tst_logic.cpp`: the key, the destinations and what they refuse, restic's words and lists, versions, names.
  `tst_placing.cpp`: how a restored item takes its place (`placing.h`).
- `tests/integration/backup.sh`: the program with the real restic on a scratch home: about 120 checks (set-up, copies, conditions, failures,
  versions, restores, another computer; the sheets and the keys of several places, a Vault that lost its keys, damaged settings).
- `tests/integration/backup_safety.sh`: what must never be lost, with the real restic: a restore killed after each rename, stopped or without room,
  names that are not text, damaged items; the locks (old, damaged, empty, dated in the future) and the backups of another computer; a wrong
  clock; a disk pulled out while it is read; the volumes of btrfs (with `GRASSFIELD_TEST_BTRFS`, a folder there); what restic and ssh are given; a full disk whose old backups would go for nothing, one where they make the room, and what a wrong
  count of that room costs at most.
- `tests/integration/backup_places.sh`: the same program with a real Samba, a real WebDAV server (rclone's) and a cloud of rclone's own
  settings: the refusals, backups, copies, versions, a full restore elsewhere, a server gone, a damaged lock, a place without room, what is kept, and the
  passwords looked for in every argument and file. SKIP without rclone or Samba, which the CI does not install.
- `tests/unit/tst_settingsbackups.qml`: the Settings pane and its sheets over a fake program; `tests/unit/settings/`: the exact verbs, the
  request on the standard input, a dev session that changes nothing.
- `tests/unit/tst_filesversions.qml`, `tests/unit/files/tst_itemversions.cpp`, `tests/unit/tst_filesbrowser.qml` (the menus): Files' Previous Versions….
- `tests/shell/session_services.sh`: the timer and the units.
- `tests/shell/snapshot_helper.sh`: the root helper over stand-ins (its command line, its environment, the entries it accepts, a waiting
  restore, `create`), its polkit policy. `tests/unit/tst_settingssnapshots.qml`, `tests/unit/settings/`: the sheets and the calls.

By hand on 2026-12-26, in a container, with restic 0.20.0:
| What | Result |
|---|---|
| An ext4 file system on a loop device: not mounted, mounted elsewhere, full, taken away during a backup, back | waits and writes nothing in the empty folder; found again; tidied and tried again, `full`; `absent`; the next backup works |
| An S3 server (moto): set-up, copy, direct backup, server gone | works; `offline` in 3 s |
| A WebDAV server frozen, not stopped, in the middle of a backup (2026-12-27) | `offline` after 1221 s; the next backup works once it answers |
| An SFTP server (OpenSSH): unknown host, known host with a key, no key | `hostkey`; works; `login` |
| Déjà Dup 50.2 in its own window: a backup of its own opened here; a backup made here opened there | versions and a full restore; its dates are listed, a file read through the same `restic mount` |
| gnome-keyring on a private bus: the key kept, read, removed | works; the key is in no file but the sheet |
| Files' Previous Versions window over the real program: a file, a folder and what it lost, a picture, an item never backed up; beside, then in place | works; a home without a Trash yet was refused (`trash`): fixed, and in the integration test |
| The snapshot helper with snapper 0.13.2 on a btrfs loop device (bootctl stood in for) | the list, a new one, the clean-up that keeps five; an odd description comes through |

**Not verified:** a real external disk pulled out, a real cloud server (S3, Nextcloud, Google Drive, OneDrive), a real Windows computer or network drive, a home of several hundred GB, a locked Vault that asks, the units in a real Grassfield
session, In Progress, sleep during a backup, and everything of the system snapshots on a real Omarchy.

## Known limits
- Old backups can free less than their size: restic writes about 16 MB together, and these stay for as long as one backup needs a part of
  them. Nothing here writes them again (`--max-repack-size 0`): a full place has no room for that.
- With "Everything, until the space runs out", what a new backup needs is an estimate (ADR-0104 section 5). Large files that were copied, or
  that only have another date, count as new: the place can then be `full` although its old backups would make the room. Two different files of
  one size and one date count as one, and so do two of one folder whose names are not UTF-8 and read alike: the old backups that one
  run gives up can then go for nothing.
- A share that needs Kerberos, or that has no password at all, has to be mounted by the system: it then works as a folder.
- Google Drive and OneDrive ask for `rclone config` in a terminal first: a sign-in button needs an application registered in the owner's
  name (ADR-0104 section 8).
- An SFTP server needs an SSH key and must already be known to SSH: Settings says so, and does not add it.
- A verification that never ends, on a computer without the memory for it, is said in the journal only, not in Settings.
- A sheet changed by hand is told apart by its first line, a key of ours or its restic commands: one that has none of them is taken for a file of the person's, and so is one that another
  program saved again as UTF-16. Words that the person added to a sheet of ours are not told from it, and go when it is saved again over it.
- One home folder per account; each account sets up its own.
- The rescue key and a restore during an installation belong to the Grassfield image (ADR-0045 OC-15), not to this repository.
