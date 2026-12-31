# ADR-0114: An app for the passwords in the Vault

Status: Accepted (asked by the owner, Q-174) · Date: 2026-12-30 · Decider: owner (the need); the lead, by delegation, for the way ·
Related: ADR-0035 (the Vault), ADR-0034 and ADR-0101 (the clipboard's history), ADR-0109 (the design rules), ADR-0112 (the last app added), ADR-0120 (between devices: replaces decision 7)

Security review: R12, before the merge (`apps/passwords`, `packaging/passwords/org.grassfield.passwords.policy`).

## Context

The owner asked for "a password manager built in, passkeys, automatic filling and synchronisation between devices". What is there:

- **The Vault** holds the passwords: the Secret Service, gnome-keyring in a Grassfield session, opened with the session (ADR-0035).
- **Sanaga** saves the logins of the websites there, one item each, with the attributes `application=sanaga`, `profile`, `site` and `user`, and fills them. It shows and
  deletes them in a page of its own, imports those of another browser, and changes one when the person signs in with another password. None can be typed in.
- **Files** saves the passwords of the network places there (`org.grassfield.NetworkPassword`).
- Nothing makes a password, says which ones are weak or used twice, takes them out, or shows the browser's and the network's in one place.

Passkeys are studied apart (ADR-0117). This decision is about the passwords.

Ways looked at:

| Way | Why not, or why |
|---|---|
| A page in Sanaga | It is where they are filled, but the network places are not the browser's, and a person who looks for "Passwords" among the apps finds nothing |
| A page in Settings | A list to search, a detail and sheets inside a page; and Settings would hold passwords in a process that does much else |
| An app with a file of its own (KeePass's format, or ours) | A second place to unlock, to keep in step with what Sanaga fills, and to back up |
| Seahorse, KWallet Manager | They show keyrings, not logins; everything the Vault holds is in them |
| **An app over the Vault** | Nothing moves. What it writes is what Sanaga fills, and it is a small process that does only this |

## Decision

1. **`apps/passwords`**, `grassfield-passwords`, `org.grassfield.Passwords`: a list, a detail, sheets (`docs/specs/passwords.md`). A Qt Quick app in its own process, packaged in grassfield-desktop. No service, no
   dependency (libsecret and polkit are there), no language is added: one directory under `apps/` and one polkit action.
2. **Only what is a person's password is listed**: Sanaga's items whose site is an `http` or `https` address, and the network places. Sanaga's own secrets (the assistant's key, the phrase of its synchronisation, the tokens of its
   connections) and other programs' items are left out where the list is made, so that no other part of the app can meet them.
3. **The person confirms with polkit before a password leaves the Vault for them**: `org.grassfield.passwords.reveal`, `auth_self_keep` for the active session, never otherwise. **An export is another action**, `org.grassfield.passwords.export`,
   `auth_self`: all the passwords leave at once and in clear, so it is asked each time and says what it is, whatever was confirmed a minute before. polkit is the session's way to ask "is it you?": Grassfield's
   authorization sheet asks, PAM checks, and the app gets a yes or a no.

   *What it is worth.* It stops somebody who sits at a session left open from reading, copying or carrying away the passwords with this app. **It does not stop a program that runs as the same person**: the Secret Service has no owner for an item, and
   answers any program of the session while the Vault is open. No confirmation in an app changes that; the windows and the documents do not claim it.
4. **A password is a short visit.** One is read at a time, when it serves; shown 30 s at most in a window that has the keyboard, in a session that is not locked; copied with the hint that keeps it out of clipboard histories, for 60 s. The window is
   in the list of those that captures and screen sharing leave black. The process is not dumpable and leaves no core file.
5. **Weak and reused passwords are said on request**, by a calculation made here from what is known without a network: a short list of common words, runs and repetitions. A measure with a large dictionary, or a query to a list of leaked passwords, was left out:
   the first is a dependency, the second sends something about a password to somebody.
6. **CSV in, CSV out.** It is the one format that Chromium, Firefox and Bitwarden all write. The file is in clear: the app says it, offers the Trash after an import, and writes an export for its owner alone.
7. (Replaced by ADR-0120: a KeePass file that the person's own programs carry. What follows is why this decision had none.) **No synchronisation is added, and there is none for passwords today.** Sanaga's synchronisation (its `src/sync.rs`) writes to a folder that another program carries between the devices: the favourites, the reading list, the open tabs, and the
   assistant's saved requests when the folder is sealed (Argon2id, XChaCha20-Poly1305). The passwords are not in it. To carry them in the sealed form is possible, and is a decision of its own: what a device that is lost still holds, how a password changed
   on two devices is settled, and a security review. Until then a password goes from one device to another through a CSV file, or by hand.

## Chosen by delegation

| Question | Choice | Why |
|---|---|---|
| What needs the confirmation | Show, copy, edit, check, compare an import, export. Not: add, delete (it asks first), copy a user name, open the site | Whatever reads a password. Adding or deleting reads none, and the owner's list named the others |
| Edit | The password there is is not shown in the sheet: an empty field keeps it. The site is not editable | The sheet can stay open for long; another site is another login |
| Another user name | A new item, then the old one is deleted; refused when that user name is there already | The Secret Service through libsecret writes a password into an item, and has no safe way to change what identifies it |
| Which profile of Sanaga | A login added or imported goes to the main one. The others are listed, with their name | Sanaga has one profile until a second is made |
| The generator | 12 to 64 characters, 20 at first; no `l I O 0 1`; symbols that sites accept; one that the app would call easy is drawn again | A password is sometimes read from a screen and typed; and the app does not propose what it then blames |
| The confirmation's length | polkit's own (a few minutes, for this process); none for an export | One setting for the whole session, and closing the app ends it |
| The names in the confirmation | "Read the passwords of the Vault", "Export all the passwords of the Vault" | It is what each action allows, for all of them |
| What an import finds changed since its plan | It stays as the Vault has it, and is counted in the result | The newest is what the browser just saved |
| A copy asked while the window has lost the keyboard to the sheet | Done when the window has it again, within 30 s | A password never appears behind something else |

## Consequences

- Exception to Q-163, asked by the owner (Q-174).
- A session without an authentication agent cannot show a password: the window says so.
- The desktop portal must have seen the process before it stops being dumpable, or it refuses it the Open and Save panels: `main.cpp` keeps that order. If the portal restarts while the app is open, import and export wait for the next start of the app.
- Sanaga reads the password in the Vault each time it fills it: one changed here is filled at once. It reads which logins there are when it starts and when its page of passwords opens: one added here is filled from then on.
- The passkeys (ADR-0117) have a part of the same window: their list, Remove and the switch. Their program keeps them; the app only asks it.
- Notes and one-time codes can become other kinds of entry; none is begun here. (The one-time codes since: ADR-0125.)
