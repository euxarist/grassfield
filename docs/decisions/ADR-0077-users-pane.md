# ADR-0077: Settings › Users through AccountsService

Status: Proposed · Date: 2026-12-13 · Decider: owner (decision Q-59 of 2026-12-13: « un panneau Utilisateurs complet via
AccountsService »), design by the integrator · Related: cahier des charges § 13 (Q-59, and Q-31: the account picker of the login
screen), ADR-0045 (Fingerprint & Key: a system D-Bus service plus polkit, the model followed here), ADR-0030 (the system
services of Settings ask polkit themselves), ADR-0019 (dev sessions change nothing), ADR-0071 (the login screen), R12 (security
review), `docs/specs/settings.md` (Users), `docs/design-system.md` sections 12.9, 12.10 and 12.16 · Number: 0077 (the next free
number after ADR-0076)

**Security-sensitive (R12).** This ADR adds a way to create, remove and change accounts, passwords and the administrator right.
It needs the dedicated security review before it ships.

## Context

Until rc14 the settings spec kept « Users & Groups (no account editing in 1.0) » out of scope, and the account's own password
was « not a Settings action ». On 2026-12-13 the owner decided otherwise (Q-59): a full Users pane in Settings that shows the
accounts of the computer and can add one (standard or administrator), remove one (keeping or erasing its home folder), change
an account's full name, picture and password, and grant or remove the administrator right. Every change asks for the
administrator's password through polkit.

What the machine offers, verified on the owner's Omarchy 4.6.0 (read-only):

- **AccountsService** is in Arch's `extra` repository at 26.27.3-1 (the sync database's `desc`, and the package itself fetched
  from the Omarchy mirror into a scratch folder, its SHA-256 equal to the database's, read, never installed). It is **not
  installed** on Omarchy 4.6.0 (`/var/lib/pacman/local` has no `accountsservice`). Its D-Bus interfaces
  (`/usr/share/dbus-1/interfaces/org.freedesktop.Accounts*.xml` in the package) and its polkit policy
  (`/usr/share/polkit-1/actions/org.freedesktop.accounts.policy`) are the ones quoted below. It is D-Bus activated
  (`org.freedesktop.Accounts.service`, `SystemdService=accounts-daemon.service`), so nothing has to be enabled.
- **The administrator right is membership of `wheel`.** AccountsService 26.27.3 is built with `wheel` as its administrator
  group (its daemon's own message "failed to set account type: wheel group not found"); polkit's admin identity on Arch is
  `unix-group:wheel` (`/usr/share/polkit-1/rules.d/50-default.rules`); the owner's administrator account is in `wheel`
  (`getent group wheel`). Omarchy manages `/etc/sudoers.d` (its migrations) but that folder is 0750: the sudoers line that
  gives `wheel` sudo was **not read** (not verified).
- `/etc/login.defs`: `UID_MIN 1000`, `UID_MAX 60000`, `ENCRYPT_METHOD YESCRYPT`, `USERGROUPS_ENAB yes`.
- libpwquality 1.4.5 is installed on the owner's machine (pulled in by systemd and gnome-disk-utility), with its headers; libxcrypt
  4.5.2 is in `core`.
- The lock screen reads the account's picture from `~/.face`, then `/var/lib/AccountsService/icons/<login>`
  (`shell/security/LockMachine.js` `accountsIconPath`, `avatarSource`), through a copy the shell makes; the login screen shows
  the initials only (`packaging/greetd/greeter` lists the accounts with `getent passwd`; it reads no picture). Neither talks
  to AccountsService.

## Decision

### 1. AccountsService over D-Bus, no Grassfield root helper

Settings talks to `org.freedesktop.Accounts` on the system bus, from the Backend's D-Bus worker as for every other system service
(`apps/settings/src/accounts.h`, `accounts.cpp`; `systembus.h` routes the `account.*` actions there). AccountsService runs as
root, checks polkit itself for each call (it asks the session's polkit agent: the Grassfield authorization sheet), and runs
`useradd`, `userdel` and `usermod` for us.

Why not a Grassfield root helper (a `pkexec` program as for updates, ADR-0033): such a helper would be new root code of ours
that parses requests, validates user names, runs the shadow tools and handles home folders: the largest R12 surface we could
add. AccountsService is the maintained, packaged service every desktop uses for exactly this; its root side and its polkit
policy are upstream's and Arch's. Grassfield ships no polkit rule, no root program and no file under `/etc` or `/var/lib` for
this pane. The cost is one dependency (section 6).

The calls, with what each needs (AccountsService 26.27.3's own documentation in its interface files):

| Pane action | Calls | polkit action |
|---|---|---|
| The list | `Accounts.ListCachedUsers`, each account's `Properties.GetAll`; logind's `Manager.ListUsers` (who is logged in) | none (reads) |
| Add Account… | `FindUserByName` (refuse a known name), `CreateUser(name, fullName, 0 \| 1)`, then `User.SetPassword(hash, "")` on the new account | `user-administration` (auth_admin_keep: one dialog for both) |
| Remove Account… | `DeleteUser(uid, removeFiles)` | `user-administration` |
| Administrator | `User.SetAccountType(1 \| 0)` (adds to or removes from `wheel`) | `user-administration` |
| Full name | `User.SetRealName(name)` | `change-own-user-data` (own account), else `user-administration` |
| Picture | `User.SetIconFile(path of a private copy)` | `change-own-user-data` (own), else `user-administration` |
| Password | `User.SetPassword(hash, "")` | `change-own-password` (own), else `user-administration` |

`SetPassword` takes the password **hashed**: Settings hashes it with `crypt(3)` from libxcrypt, yescrypt (`$y$`, as
`login.defs` says), a new salt each time, and sends only the hash; the typed password never goes on the bus, is never logged and
is dropped from the sheet's fields as soon as the request is built (as Disk Encryption's sheet does, ADR-0045 OC-8).

### 2. Who may do what (AccountsService's polkit policy, unchanged)

From `org.freedesktop.accounts.policy` in 26.27.3:

| Action | Any | Inactive | Active session |
|---|---|---|---|
| `org.freedesktop.accounts.user-administration` | auth_admin | auth_admin | **auth_admin_keep** |
| `org.freedesktop.accounts.change-own-password` | auth_admin | auth_admin | **auth_admin** |
| `org.freedesktop.accounts.change-own-user-data` | yes | yes | **yes** |
| `org.freedesktop.accounts.set-login-option` | auth_admin | auth_admin | auth_admin_keep (not used) |

So: managing any account, the administrator right and another account's password ask for an administrator's password (a
member of `wheel`), kept for a few minutes; changing one's **own password** asks for an administrator's password every time
(a standard account cannot change its own password here without one); changing one's **own full name or picture asks for
nothing**: AccountsService's policy allows it. That last point departs from the wording of Q-59 ("every change asks for the
administrator's password"); Q-59 also says that AccountsService's own polkit actions apply, and we keep them as shipped rather
than add a polkit rule of our own (a rule would be new R12 surface and would leave a standard account unable to change its
own picture). **Open for the owner**: whether to ship a rule making `change-own-user-data` auth_self or auth_admin_keep.

### 3. Threat model and guards

Every guard runs twice: the page dims the control and says why (`Users.js`), and the Backend reads AccountsService's state
again right before it acts and refuses (`accounts.cpp`, `removalProblem`, `demotionProblem`), whatever the page sent.

- **The last administrator.** The only administrator account can neither lose the right nor be removed. Without it nobody could
  run sudo, approve a polkit prompt or give the right back.
- **The account in use** cannot be removed (userdel under a live session leaves the session without its owner). It may give up
  its own administrator right while another administrator exists, after a confirmation that says only another administrator
  can give it back.
- **A logged-in account** cannot be removed (logind's `ListUsers`); when logind does not answer, no account can be removed
  ("whether that person is logged in cannot be read"). AccountsService and `userdel` would otherwise kill or orphan its session.
- **Only listed accounts.** An action names an account by uid; the Backend acts only on a uid of the list it has just read
  (`ListCachedUsers` without AccountsService's system accounts and without uid 0), never on a path or a name the page sends.
- **Names.** A new login name is 1 to 32 of `[a-z0-9_-]`, starting with a lower-case letter or `_` (useradd's rule without
  machine accounts' `$`). A name is refused when the system has a user **or a group** of that name (`getpwnam_r`,
  `getgrnam_r`: `useradd` makes a group of the login's name) or when AccountsService knows it (`FindUserByName`). A full name
  is 1 to 128 characters with no control character, no `:` (the passwd separator) and no `,` (AccountsService refuses it; the
  login screen cuts the GECOS field at its first comma). Every action map is checked for its exact fields and types; an extra
  field is a refusal (`validAccountAction`).
- **Password quality.** When libpwquality is installed, the system's `pwquality.conf` decides (`pwquality_check` with the login
  name, loaded at run time with `QLibrary`: not a link dependency); its own words go behind Show Details, the sheet says "the
  password is too easy to guess". Without it, at least 8 characters. Checked before any call, so a weak password makes nothing.
- **Nothing half made.** A refused or cancelled polkit dialog makes AccountsService answer `PermissionDenied` and change nothing.
  Add Account is two calls: if `SetPassword` fails after `CreateUser`, the Backend removes the new account again with its new
  home folder (`DeleteUser(uid, true)`, within the same kept authorization) and says so; if that removal fails too, the answer
  names the account, which has no password (nobody can log in to it) and stays in the list to be removed.
- **The picture.** The person chooses a file through the system's file chooser (the desktop portal's Open panel). Settings never
  hands that file to AccountsService. It opens it with `O_NOFOLLOW | O_NONBLOCK` (a link is refused, a FIFO never waits), checks
  that it is a regular file of at most 20 MiB, a PNG or a JPEG by its first bytes and at most 8192 pixels a side (read from the
  header before decoding), decodes it, cuts its centre square, scales it to at most 256 × 256 and writes a **new PNG** (no
  metadata: no location, no camera) to a 0600 file in the session's runtime folder. AccountsService then copies that file
  itself, reading it as the caller (it refuses a file that is not regular, or one too large) into
  `/var/lib/AccountsService/icons/<login>`; Settings removes its copy once AccountsService answered. Settings never writes under
  `/var/lib`.
- **Shown pictures.** The pane shows an account's picture only when AccountsService's `IconFile` is exactly
  `/var/lib/AccountsService/icons/<login>` and that path is a regular file (not a link) of at most 1 MiB; anything else (an
  account's own `~/.face`, which another account controls) shows the initials. The image is decoded off the GUI thread at the
  size it is drawn.
- **The home folder choice.** Remove Account… asks first (a destructive sheet, Cancel the default): **Keep the home folder**
  (the default: `removeFiles` false; its files stay, reachable by an administrator) or **Erase the home folder** (`removeFiles`
  true; "This cannot be undone."). AccountsService refuses to erase a home that is the root file system.
- **Dev sessions** (ADR-0019) read the list (a canned one in the visual tests, `GRASSFIELD_ACCOUNTS_FIXTURE`) and change nothing:
  the Backend refuses every `account.*` action there, and the D-Bus guard lets only the reads of `isAccountsReadCall` through.
- **The Vault.** The login keyring is unlocked with the login password (Omarchy's PAM stack). AccountsService changes the
  password with `usermod`, not through PAM, so the Vault keeps the old one; the sheet for the account in use says so.

### 4. Changes made elsewhere

The Backend follows AccountsService's signals on the system bus (`Backend.followBus("accounts")`): `UserAdded` and `UserDeleted`
on `/org/freedesktop/Accounts`, and `Changed` on every account. Each becomes `busChanged("accounts")` (at most once per 1.5 s
while they keep coming), and the pane reads the list again; an account sheet whose account was removed closes. The pane also
reads again when the window is active again (the polkit sheet closed) and after each action's answer.

### 5. Out of scope

Groups other than the administrator right; renaming a login or moving a home folder; the login shell; automatic login;
parental controls; guest accounts; password hints, expiry and "change at next login"; accounts of systemd-homed and of a
directory service beyond what AccountsService itself allows (they are listed; a change AccountsService refuses is said);
fingerprints of another account (Fingerprint & Key stays the account's own).

### 6. Packaging

`accountsservice` becomes a dependency of `grassfield-desktop` (`packaging/arch/PKGBUILD`, with a comment saying why). Install and
update: pacman installs it with the package or with the upgrade that brings this version; it is D-Bus activated, so
no service needs enabling and no step is asked of the person. Uninstall: pacman leaves it as an orphan dependency; it holds no
Grassfield file and nothing of ours depends on it afterwards. Settings links libxcrypt (`libcrypt.so.2`, in `core` and already a
dependency of AccountsService and shadow) and loads libpwquality only when present.

The lock and login screens do not use AccountsService: the lock reads the picture file directly and falls back to the initials,
the login screen lists accounts with `getent`. Both keep working when AccountsService is absent or stopped. With the pane, the
lock screen shows the new picture unless the account has its own `~/.face`, which the lock reads first (a known limit: the lock's
order is R12 code of `shell/security`, unchanged here).

## Consequences

- One new dependency, no new root code, no polkit rule, no file written outside the person's own runtime folder.
- Changing the account's own password now exists in Settings, with an administrator's password (AccountsService's policy).
- The settings spec drops its "no account editing in 1.0" exclusion; the cahier records Q-59.
- Tests: `tests/unit/settings/tst_accounts.cpp` (a canned AccountsService: every guard, each polkit refusal, the picture's copy on
  real files, the hash), `tests/integration/settings_dbus.sh` section 16 (a fake AccountsService and logind on a private bus, the
  real D-Bus code), `tests/unit/tst_settingsusers.qml` (the pane and its sheets), `tests/visual/users-pane.sh` (nested captures
  with a canned list).
- Not verified: the pane against a running accounts-daemon (it is not installed on the owner's machine, and the tests never touch
  the real system bus); the sudoers rule for `wheel` (unreadable); the account sheet's file chooser through the portal.

## Alternatives considered

- **A Grassfield root helper** (pkexec, our own validation, `useradd`/`userdel`/`usermod`): the most R12 surface; rejected.
- **Omarchy's terminal** with `sudo useradd …` behind a sheet (ADR-0045's pattern for setups): a technical step for the person,
  against the delegated rule "no technical step for the end user"; rejected.
- **libaccountsservice** (the C client library): a GLib main loop in the Settings process for what five D-Bus calls do;
  rejected.
- **Writing the picture to `~/.face`** as well, so the lock shows it at once: writes into the account's home (another account's,
  for an administrator) as the caller; rejected.
