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
5. **By entry, by identifier and date.** The newer version wins, the older one goes to the entry's history in the file. A login without a common identifier is the same one when the site and the user name are the same. Deletions travel. Many deletions at once
   (more than five, and more than half of what was common) wait for the person's answer.
6. **The password of the file is in the Vault**, in an item that no list shows: the synchronisation runs without asking. Turning it on, joining a file and turning it off ask with a polkit action of their own, `org.grassfield.passwords.devices`
   (`auth_self`, not kept): all the passwords go to another place at once, as in an export.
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
| Another program's copies left by a conflict | Brought in like another device's changes, then moved to the Trash; at most 20 | They are what the person would otherwise merge by hand; the Trash because it is theirs |
| The time of a change made elsewhere | A change on one side goes to the other; the dates decide when both sides changed, and when the file's entry is older than it was: then an old copy came back, and the Vault's stays | See "Consequences" |
| Turning it off | The file stays, its password leaves the Vault | Other devices use it |
| A network share | Used like any folder, bounded in time | It is one of the ways people carry files |

## Consequences

- Exception to Q-163, asked by the owner (Q-174). R-6.20.7 is amended; R-6.20.2 has one more confirmation.
- The file is as safe as its password, and it is in more places than the Vault: the window and `PRIVACY.md` say so.
- A program that runs as the person can read the file's password in the Vault as it reads the others (ADR-0114, 3). It gains nothing by it: the passwords are the same.
- **When both sides changed, the dates decide**, and they are the devices' clocks. A device whose clock is an hour fast wins against a change made elsewhere in that hour; the version that lost is in the entry's history, in the file. Nothing is lost, and nothing
  here can tell that it was wrong.
- A password that was changed on another device is in the Vault after the next run, a quarter of an hour later at most with the session open; Sanaga reads the Vault each time it fills.
- An old version of the file put back, by hand or by whoever carries it, changes no password here: its dates are older than those known. A login that was deleted since comes back with it.
- grassfield-desktop links zlib, which qt6-base already brings.
- Not here: the passkeys between devices, sharing with somebody, one-time codes, a file on the phone's side (it is KeePassDX's, KeePassium's or Strongbox's).
