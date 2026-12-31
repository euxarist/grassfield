# ADR-0121: The one-time codes in Grassfield Passwords

Status: Accepted (asked by the owner, Q-175) · Date: 2026-12-30 · Decider: owner (the need); the lead, by delegation, for the way ·
Related: ADR-0114 (the Passwords app; this adds to it), ADR-0120 (between devices), ADR-0035 (the Vault), ADR-0066 (zbar), ADR-0119 (qrencode)

Security review: R12, before the merge (`apps/passwords/src/otp.cpp`, `otppicture.cpp`, `otpmigration.cpp`, `codes.cpp`, `tool.cpp`, `csv.cpp`, `passwordsapp.cpp`, `apps/recognition.h`, the fourth action of
`packaging/passwords/org.grassfield.passwords.policy`).

## Context

Many sites ask for a code of six digits after the password. An app on a phone makes it, from a key that the site gave once and from the time (TOTP, RFC 6238). The owner asked whether the password manager can be that app, and decided that it is, in the rc22.

A person who takes it up wants to stop using the other app. So it must take the keys that they have there, also for the sites whose password is not here, and it must let them go elsewhere again.

| Where the key can be | Why not, or why |
|---|---|
| In Sanaga's item, beside the password | The item is Sanaga's: it writes the password over it at each change, and the key would go with it. Anything that shows or fills the password would hold the key too |
| In the attributes of an item | They are what the Secret Service finds an item by: it gives them to whoever lists the items, without reading any secret |
| In a file of ours | A second place to unlock and to back up (ADR-0114) |
| **In an item of its own, in the Vault** | Kept as the passwords are, opened with the session, found by its names. Sanaga asks for the items of `application=sanaga`, and never meets it |

| How a key comes in | Why not, or why |
|---|---|
| The camera | A code to scan is on this very screen, not before the camera. Another device's screen can be photographed: a picture is read |
| A reader of QR codes inside the app | The shell has one place that takes pictures of the screen, and it leaves this window black (R-6.20.2). A picture made there with the capture tool can be chosen or pasted here |
| **Typed or pasted; the address; a picture** | Every site shows the key beside its code. The picture goes to zbarimg, a base package of Omarchy that Preview and the capture tool already run (ADR-0066) |

## Decision

1. **The key is an item of its own**, of the schema `org.grassfield.OneTimeCode`, without `application=sanaga`: Sanaga neither lists it nor fills it, and the synchronisation, which asks for the logins, never sees it. Its secret is an `otpauth://totp/` address
   in one form, the one that other apps read and write. It has the `profile`, `site` and `user` of its login, or the `issuer` and `account` of an account whose password is not here. It holds neither the key nor its form in an attribute.
2. **TOTP only**: SHA-1, SHA-256 or SHA-512, six to eight digits, 10 to 300 seconds. The calculation is Qt's (`QMessageAuthenticationCode`): no dependency is added. What counts its uses (HOTP), and any other kind of address, is refused
   with a sentence that says why: a counter that is not the same in two places locks the person out.
3. **Three ways in**: the key, with spaces, small letters or without its padding; the address; a picture of the QR code, chosen or pasted. The picture is decoded in the app, within Preview's bounds and by the decoders of five formats; zbarimg gets grey points on its
   standard input, and is asked for the text on its output and nothing else. The app puts the key in no argument, no environment variable, no journal and no file. What it came from still holds it, and the window says so: it offers the Trash for a file, and
   where a picture is pasted it says that it stays in the clipboard and in its history. **The export code of Google Authenticator** (`otpauth-migration://`) is read too, by a small parser with its own bounds, because it is what people have when they come from it.
   The current code of one account is shown before anything is kept, to be compared with the other app's or typed on the site. The several accounts of an export code are shown by their names, as an import is, without their codes. A key is kept once the address that
   would hold it was read back and makes the same codes.
4. **A code is seen like a password** (R-6.20.2): the same confirmation, 30 s at most, only while the window has the keyboard and the session is open, black in the captures, copied for a minute outside the clipboard's history. While it shows it changes by itself; how
   long it lasts is a ring and a number of seconds, and a screen reader is told once how often it changes.
5. **A way out.** "Show the Setup Key" gives the key of one account, as a QR code (qrencode, on its standard input, as for the phone as a camera) and as text. It asks each time, with a polkit action of its own, `org.grassfield.passwords.setup-key` (`auth_self`):
   the export's question speaks of all the passwords and of a file, and a question must say what it allows. The import reads the key's column in the CSV files of other managers. The export writes no key, and says so.
6. **A code goes where its login goes.** The question that deletes a login says that its code goes too. Another user name takes the code along. When the synchronisation, or Sanaga, takes the login away, the code stays and stands alone in the list: nothing deletes a key
   without a question that named it.
7. **The codes do not travel in the KeePass file** in this version, and the window says it where the file is set up. The fields that other apps put there for their own codes (`otp`, `TimeOtp-…`) are kept as they are.
8. **The list holds no secret.** A row that has a code shows a clock, whose name is said by a screen reader and under the pointer.

## Chosen by delegation

| Question | Choice | Why |
|---|---|---|
| Whether the password and the code should be in one place | They may be; the window says to keep the recovery codes elsewhere | The code protects from a password that was stolen on the site or guessed, and still does. It does not protect from somebody who has this session open; neither did a password alone |
| A key that is there already | Never written over: by an addition, by an import, by another user name. The person deletes it first | It may be the only copy, and the site gives it once |
| How long the setup key shows | 2 minutes, and no longer than the window has the keyboard | 32 letters typed on a phone take more than 30 s |
| The confirmation of an addition | None | It reads nothing of the Vault, as for a password (ADR-0114). The code that shows is made from what the person just gave |
| The digits of a code that is being added, when another window has the keyboard | Dots; the key stays until the sheet closes or the session locks | The person goes to the site and comes back |
| The shortest key | 10 bytes, 16 letters | What sites give. RFC 4226 wants 16 bytes, and many give 10; a shorter text is a word typed by mistake |
| The bounds of the period | 10 to 300 s | 30 and 60 are in use. Under 10 nobody types it in time |
| Names from the key's address | One line, 256 characters, without what turns the direction of a text | They are shown, and the Vault finds the item by them |
| A picture | PNG, JPEG, WebP, BMP or GIF, 32 MiB, 16384 points a side; one code of this kind in it | A photograph or a capture. Two codes: which one was meant is not to be guessed |
| Without zbar | A sentence says that it is missing and that the key can be typed | It is an optional package for Grassfield, which Omarchy installs |
| The picture that was used | The window offers the Trash | It still holds the key, like the CSV file of an import |
| A CSV line with a code and no website | An account that stands alone, under its own name. A password on that line is left out: the line says it, the plan counts it, and so does the question about the Trash | Those of an authenticator are such lines. A password without a website is given to no site |
| Two keys of one name in a file or an export code | The first is kept, and the line of the other one says that another key has this name | An item is found by its names. "Twice" is for the same key only |
| A code whose names the Vault has already | It is not added, the line says that the two were not compared, and the question about the Trash says how many there are | The one that is here works until the site says otherwise, and the file may be of the day before. To compare them, or to choose, is the person's |
| An order when a login is deleted | The login, then its code | If the second fails, the code is in the list by itself, and the window says so |
| An order for another user name | Both are there under the new name before either goes under the old one | An error or a lock leaves a code too many, never one too few |
| The clock of the computer | Not checked | The system keeps it. The sheet says to look at it when the site refuses the code |

## Consequences

- Exception to Q-163, asked by the owner (Q-175).
- The confirmation `org.grassfield.passwords.reveal` now covers the codes too, and its words say it.
- What ADR-0114 says of the confirmations holds here: they stop a person at a session left open, not a program that runs as the same person.
- The key is in the Vault of this computer, in no file of the app, and in the backups of the home folder, which hold the keyring as it is, encrypted with its password or in clear when it has none, as Omarchy's default one (ADR-0035): the sheets say that it is in the backups. A backup that is put back in place leaves the keyring of the day alone (`docs/specs/backup.md`, BK18).
- A computer that is lost, or a keyring that breaks, takes the codes with it when no backup has them: the sheets say to keep the recovery codes of the site, and "Show the Setup Key" gives a second device the same codes.
- A login that another device renames through the KeePass file is a login that went and one that came: its code stays under the old name, alone, and is added again to the new one with its setup key.
- The codes between devices are for later: the other apps have more than one form for them (`otp`, `TimeOtp-…`), and two keys of one account need a rule of their own.
