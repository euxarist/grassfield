# ADR-0120: The passwords between a person's devices, in a KeePass file

Status: Accepted (asked by the owner, Q-174) · Date: 2026-12-30 · Decider: owner (the need); the lead, by delegation, for the way ·
Related: ADR-0114 (the Passwords app; this replaces its decision 7), ADR-0035 (the Vault), ADR-0117 (the passkeys)

Security review: R12, before the merge (`apps/passwords/src/kdbx.cpp`, `kdbxentries.cpp`, `syncplan.cpp`, `sync.cpp`, `synconce.cpp`, the third action of `packaging/passwords/org.grassfield.passwords.policy`,
`packaging/systemd/grassfield-passwords-sync.*`).

## Context

The owner asked for "synchronisation between devices" with the password manager. The passwords are in the Vault, which is of one computer. A person's other devices are other computers and, first of all, a phone.

| Way | Why not, or why |
|---|---|
| A server of ours | An account, a service to run and to answer for, and the passwords of everybody in one place |
| Sanaga's own folder (sealed, another program carries it) | Its format is known to Sanaga alone: no phone reads it |
| Another service's protocol (Bitwarden) | Network code and an account in the app; one more server for whoever wants none |
| Straight between the devices, on the local network (Grassfield Connect) | Both must be on at the same time, and an app of ours is needed on the phone |
| **A KeePass file in a folder that the person's own programs already carry** | KDBX 4 is documented by use, encrypted as a whole, and read by KeePassXC (Windows, macOS, Linux), KeePassDX (Android), KeePassium and Strongbox (iPhone), which fill passwords in on the phone. No server, no account, no network code |

## Decision

1. **One file, KDBX 4, where the person puts it.** Grassfield makes it or uses one that exists. Nextcloud, Syncthing or a drive carries it; Grassfield has no code for any of them. Off at first.
2. **The Vault stays the place where the passwords are** (R-6.20.1). The file is a second copy, brought together with it: what Sanaga fills does not change, and nothing new must be opened to use a password on this computer.
3. **The format is read and written here**, with OpenSSL (AES-256-CBC, ChaCha20, HMAC-SHA-256, Argon2), zlib and Qt's XML reader: three libraries that are there. A library of KeePass's own format in C++ would have been a dependency for a few hundred
   lines. Two things keep this honest: a file is written only after what was made has been read again and compared with what was meant, and the tests exchange files with KeePassXC and pykeepass, both ways.
4. **What goes: the logins of the websites**, in the standard fields. Not the network places, not the passkeys, not Sanaga's own secrets. **What is there stays**: groups, other entries, attachments, history, custom data and what this app has no
   name for are kept and written back. When something of the file's structure is not known, the file is read only and the window says so.
5. **By entry, by identifier and date.** The newer version wins, the older one goes to the entry's history in the file. A login without a common identifier is the same one when the site and the user name are the same. Deletions travel, except those that
   may be none: more than five logins that are gone from the Vault, fewer when it looks like the keyring of an earlier day, and more than five that are more than half of what was common gone from the file wait for the person's answer. **Every device ends with the same logins and the same passwords**, whatever the order in which
   things were changed and carried: the copies of a conflict are brought into the file first, what changed in the Vault goes to the file, two entries of one login become one, and then the Vault takes what the file says.
6. **The password of the file is in the Vault**, in an item that no list shows: the synchronisation runs without asking. Turning it on, joining a file, showing or copying its password and turning it off ask with a polkit action of
   their own, `org.grassfield.passwords.devices` (`auth_self`, not kept): all the passwords go to another place at once, as in an export, and the password of the file opens all of them there.
7. **When.** The app open: at its start, after a change, by a button. The app closed: a short run of `grassfield-passwords --sync`, started by a user timer and by a path unit that watches the folder of the keyrings. Both units are enabled when the person turns
   this on and disabled when they turn it off. The run ends at once when the session is locked or not on the screen, and never asks for the Vault to be opened.

## Chosen by delegation

| Question | Choice | Why |
|---|---|---|
| The password of a new file | One that the app calls easy to guess is refused; the app can propose one: twenty letters and digits in four groups (99 bits) | Whoever has the file can try passwords for ever. It is typed on a phone once: groups, no symbols, no letter that looks like another |
| The function of a new file's key | Argon2id, 64 MiB, 10 passes, 2 lanes | 0.6 s of processor time on a common computer, a few seconds on a phone, and every app named above reads it |
| The bounds of a file that comes from elsewhere | 64 MiB, 128 MiB unpacked, 64 levels of XML, 512 MiB for its key | A key may ask for terabytes: such a file is refused with a sentence that says what to change in the other app |
| Entries of the recycle bin, templates, and those whose fields refer to others (`{REF:…}`) | Not brought here, kept as they are | No browser could fill them |
| A login deleted here whose entry has notes, attachments or fields of its own | To the file's recycle bin | More would be lost than was deleted |
| Another program's copies left by a conflict | Brought in like another device's changes, then moved to the Trash; at most 20 a run | They are what the person would otherwise merge by hand; the Trash because it is theirs |
| When, and at what cost | Before the file and the Vault are compared; for 30 s in all; never for a key that asks for more than the file's own; one that does not open is looked at once, and one that ends the process three times | What a copy holds is not missing: compared first, the file would get it a second time, and each device would keep another of the two. Whoever can write in the folder can leave a file with such a name. The file's own cost is the one that the person accepted |
| Two devices that merge the same copies | The same rule on both, that needs nothing but the two files: the later date; in one second, what they say; the history of both. A deletion is dated a second after the version that was deleted | Then they make the same file, and there is nothing left to exchange. A deletion dated of the day would take with it a password that another device had saved in between |
| Two entries of one login | One stays: the newest, or the one that a person made something of (a title, notes). The other one's versions go to its history. Two that a person made something of stay, and so do two whose addresses have different paths: they are two accounts of one site | A login that is there twice has two passwords, one of which is wrong. An identifier made from the site and the user name would have avoided it too, but a deletion on one device would then take with it what another one had just added without knowing |
| What proves that an item of the Vault is the one of a pair | The date it was made, or the entry's own site, user name and profile. The file's password missing from the Vault: every pair is forgotten | The Secret Service names an item by a number, and a keyring that is made again starts from the first one. A digest of the site and the user name would have told anybody who reads the state which guesses are right; a date tells nothing |
| A file older than one that was seen | By the latest date in it. Nothing is deleted here for it, and what it misses goes to it again, with the dates that it had; the third time in a row the window says that the program which carries it is at fault | A deletion that was taken back since is in the older file. Refusing the older file would leave it broken for the other devices |
| Another program that writes the file at the very moment of ours | The two files change places in one step, and a version that nobody read stays beside as the copy of a conflict | No program of the four waits for another one, and a lock that only this app takes would stop nobody |
| What a browser saves during a run | Each item is looked at again before it is written over, and read again after; the next run finds that both sides changed | The Secret Service has no "write if it is still this one", and dates its items to the second. A password that is saved between that look and the write is written over; when one login is saved twice in the second in which a run reads it, the second password may not go to the other devices before the login changes again |
| A run that ends while it writes the Vault | What it is about to write is noted before the first write (numbers and dates), and without that note nothing is written. A run that is stopped says what it wrote and writes nothing more. After a process that ended, the next run finds the note, and takes what is as the file said for the file's | What came from the file would else be taken for a change made here, with the date of the write, and win over what another device saved before it |
| Deletions in the Vault that may be none | More than five are asked about, whichever they are. Fewer: when nothing that was common is left, when a login is older than it was, or when two or more of those that are missing were made after the last change known of what is left | The Secret Service keeps no trace of what was deleted. A keyring of an earlier day lacks what was made since; an older login that is missing as well may have been deleted after that keyring came, and says nothing of the others. Somebody who deletes the two logins that they made last is asked too: one answer costs less than a login that is gone everywhere |
| What an answer "Delete" is for | The logins that the question counted when it was given, which the state keeps by their identifiers. Any other one that is missing by then is asked about | The Vault or the file may be replaced between the question and the answer, and the person speaks of what the window said. A second question costs one more click |
| An entry that another program put in the recycle bin | A deletion when it is the version that is known here, or a later one | The entry in the bin is what whoever put it there had seen. One from before says that they had an older file, and the last password was never in it |
| A file of another device with a password that is easy to guess | Used, and the window says so | It is the person's file, and other devices have its password; refusing it would only keep them from their passwords |
| The time of a change made elsewhere | A change on one side goes to the other; the dates decide when both sides changed, and when the file's entry is older than it was: then an old copy came back, and the Vault's stays. When the Vault's login is older than it was, an old keyring came back, and the file's stays | See "Consequences" |
| Turning it off | The file stays, its password leaves the Vault | Other devices use it |
| A network share | Used like any folder, bounded in time | It is one of the ways people carry files |

## Consequences

- Exception to Q-163, asked by the owner (Q-174). R-6.20.7 is amended; R-6.20.2 has one more confirmation.
- The file is as safe as its password, and it is in more places than the Vault: the window and `PRIVACY.md` say so.
- A program that runs as the person can read the file's password in the Vault as it reads the others (ADR-0114, 3). It gains nothing by it: the passwords are the same.
- **When both sides changed, the dates decide**, and they are the devices' clocks. A device whose clock is an hour fast wins against a change made elsewhere in that hour, and nothing
  here can tell that it was wrong. The version that lost is in the entry's history, in the file, for as long as the file keeps it: how many versions an entry has is a setting of the file, which another program may put at none.
- A password that was changed on another device is in the Vault after the next run, a quarter of an hour later at most with the session open; Sanaga reads the Vault each time it fills.
- An old version of the file put back, by hand or by whoever carries it, changes no password and deletes no login here: its dates are older than those known, and the file has them again after the run. A login that was deleted since comes back with it.
- An old copy of the keyring put back is told by its dates when a login that both sides had was changed since: the passwords of the file stay, and the logins that are not in the Vault are asked about before anything is deleted. When
  logins were only added since, two or more that are missing are asked about as well, with whatever else is missing. One that lacks a single login, and where nothing else is older, cannot be told from one where that login was deleted: it goes from the file too, without a question. Two such keyrings, put back one after the other with a run between them, are looked at one by one: where each lacks a single login that
  the last run knew, neither is asked about. What was deleted since comes back with the old keyring.
- KeePassXC deletes nothing when it merges two files by hand, in the mode it begins with: a login that was deleted here comes back from an older copy that is merged there. Syncing the one file, and leaving the copies to this app, does not do that.
- What another program than Grassfield deletes for good is dated of that moment, by its clock: a password that another device had saved before that date, and that had not arrived yet, goes with it, and no history has it. In the recycle bin it is another matter: the entry says which version was
  deleted.
- grassfield-desktop links zlib, which qt6-base already brings.
- Not here: the passkeys between devices, sharing with somebody, the one-time codes (ADR-0121 keeps them on this computer), a file on the phone's side (it is KeePassDX's, KeePassium's or Strongbox's).
