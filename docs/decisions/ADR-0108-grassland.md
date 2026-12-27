# ADR-0108: `grassland`, software from the terminal with the habits of `dnf`

Status: Accepted · Date: 2026-12-27 · Decider: owner, the whole plan, on 2026-12-27 (cahier des charges, section 13, Q-148 to Q-151) · Related: cahier des charges § 6.17; ADR-0037 (the Store: sources, plan checks, its root
helper), ADR-0033 (updates), ADR-0046 (what may be removed), ADR-0049 (what a Flatpak can reach), ADR-0080 (update, then install),
ADR-0019 (run mode), R12 · Amends: ADR-0037 SD1, for the terminal only (point 4) · Behaviour: `docs/specs/grassland.md` ·
Number: 0108 (0102 to 0107 are used by open pull requests on 2026-12-27)

**Security-sensitive (R12).** Steps 2, 4, 5 and 7 add or drive programs that run as root. Each needs the dedicated security review before it
merges.

## Context

Whoever comes from Fedora types `dnf install firefox`. On Grassfield the same person must know pacman for Arch's packages, flatpak for
Flathub's, yay for the AUR's and `omarchy update` for the system. The Store hides that from the mouse, not from the terminal, and it installs apps only.

### Owner decisions (2026-12-27, in conversation)

| Subject | Decision |
|---|---|
| The command | It is named **`grassland`**, works as `dnf` does, shows the versions of the different sources with their details and lets the person choose |
| What it installs | **Every package**, not only apps |
| Beyond `dnf` | All the additions discussed that day: `doctor`, `export` and `import`, `why`, `switch`, the help for a command that is not there, the translation with its app, `webapp`, `permissions`, `needs-restarting`, `channel`, `audit`, `--json` |

### What was measured (2026-12-27)

Read from Arch's mirror, the AUR's web service and Flathub, and run in throwaway `fedora:43` and `archlinux:base` containers. Nothing was run on a real
Grassfield computer; Omarchy's repository could not be reached.

- **Firefox.** Arch `extra`: 162.0.2-1, 88 MiB to download. Flathub: 162.0.2, 126 MiB, verified, plus its runtime (up to 640 MiB installed) when it is not
  there yet. The AUR: no package of that name, and 414 whose name holds "firefox".
- **The Store's root helper installs few of Arch's packages.** 1,633 of 15,847 packages own an application entry (SD1's rule). Run through `sudo`
  against Arch's mirror, the real helper installed and removed `xterm` (exit 0), refused to install `ripgrep` (exit 7) and to remove it (exit 6). `git`,
  `nodejs` and `podman` own no entry either.
- **Over SSH the Store's path is closed**: its polkit action says `allow_any` and `allow_inactive` `no`. `sudo` works there, and
  `grassfield-channel-set --sudo` is the precedent.
- **The same app in two sources.** Of Flathub's 3,429 apps, the Store's rule (equal ids, with or without `.desktop`) finds 564 in Arch's AppStream;
  with the entries each names (`<launchable>`), 644 (the rule rewritten in a probe, on the 1,427 desktop applications of Arch's data). Equal names alone would add 94, some of them wrong
  (`com.expidusos.calculator` would be `gnome-calculator` or `kalk`). The Store uses the rule to hide Flathub's copy; here both are wanted. Arch and Flathub
  now give Firefox the same id, which the last section of `docs/specs/store.md` does not say yet: corrected with step 1.
- **Names are where a person from Fedora gets lost.** Of 31 common Fedora names picked for the test, 10 are Arch's, 2 are provided by a package, 3 differ by their capitals
  only and 16 do not exist (`httpd` is `apache`, `golang` is `go`). Arch's repositories hold 5 packages that end in `-devel`: headers come with the library.
- **`dnf`'s commands** were read from `dnf5` 5.2.18 of Fedora 43 (`dnf --help`, and the help of `install`, `upgrade`, `check-upgrade` and `history`).
- **A command that is not there.** bash reads `/etc/bash_completion.d/` in every interactive shell once `bash-completion` is installed, and fish reads
  `/usr/share/fish/vendor_conf.d/`: a handler placed there answers in both, and never in a script. zsh has no such folder: not tested.
- **The AUR is the dangerous source.** In June 2026 attackers adopted orphaned packages and changed their build scripts: more than 1,500 packages
  (phoronix.com/news/Arch-Linux-AUR-More-Than-1500). In July 2025 `firefox-patch-bin` installed a remote-access trojan
  (theregister.com/2025/07/22/arch_aur_browsers_compromised).

## Decision

1. **One program over the Store's core.** `grassland` is a C++ program of `apps/store`, installed as `/usr/bin/grassland` by the package
   `grassfield-store`, which the installation script installs. The Store's sources that need no window (pacman, the plan checks, AppStream, Flatpak, the AUR,
   the catalogue, translations, removal) become a library of their own, without Qt Gui, that the window and the command share. No new dependency, language,
   service or top-level directory. pacman stays the engine for Arch's packages; the person no longer types it.
2. **`dnf`'s words, options and questions**, with one rule: no command of `dnf` ends in "unknown command". What Arch does otherwise is explained and followed by what to type
   (the table of the spec).
3. **The sources are shown, and one is recommended.** Two copies are the same app by their ids and entries, or because the signed catalogue says so, never by their name alone.
   Arch's package is recommended, then Flathub's. `--from-repo=` chooses, as `dnf`'s option does; `-y` takes the recommended one.
   - The **AUR** stays off until turned on (ADR-0037 ST2). It is never recommended, never taken by `-y` and never offered in place of a name that was not found.
   - **Flathub** stays off until turned on. `grassland` offers it once, at the first install where a person can answer. The setting is the Store's own.
4. **A root program of its own, started by `sudo`.** `/usr/lib/grassfield/grassland-helper` accepts any package of the configured repositories: this amends SD1 for the terminal alone.
   - It has **no polkit action and no `sudoers` file**. Whoever may run it may already run `sudo pacman`, so it gives nobody a new right.
     The Store's helper and its action do not change: a program of the session still cannot install more than apps through them.
   - It keeps the Store helper's guards: a closed argument vector, no variable read, repository names only (never a file or an address), never `-Sy`,
     never a plan that changes an installed package, nothing while an update is unfinished, the same list of packages that are never removed (the system's, Omarchy's,
     Grassfield's), the same lock, a transient system unit so that closing the terminal cannot cut pacman.
   - The list of packages never removed stays code, in each program; the shared vectors `tests/fixtures/store/removal-vectors.json` keep the copies equal.
5. **Updates use the runs that exist.** In a Grassfield session `grassland upgrade` starts `grassfield-update-run` and shows its state. Elsewhere (SSH, a text console)
   it runs `omarchy update` in the same terminal: the update helper finds the person through pkexec, so it cannot be started by `sudo` as it is. No new root code for updates.
   One package of a repository is never updated alone; a Flatpak is.
6. **Fedora's names.** A table in the package gives Arch's name for Fedora's, and rules cover the families (`-devel`, `python3-`). The command always says the name it understood.
   `-y` follows the table and the rules, never a guess by likeness.
7. **What runs as the person** keeps the Store's paths: Flatpaks in the person's own installation, web apps by Omarchy's command, AUR packages by
   `grassfield-store-run` and its pinned commands, in the terminal the person is already in.
8. **The additions** are commands of the same program, each specified with what it must not do:
   - `switch` installs the new copy, checks it, then removes the former one. Neither copy's data is moved or deleted, and it says so first.
   - `import` shows its plan before anything, and asks for each AUR package on its own.
   - `doctor` reads, then proposes. It changes nothing without a yes.
   - `audit` runs Arch's own `arch-audit` when it is installed, and offers to install it. Grassfield keeps no list of flaws.
   - `webapp` gives Omarchy's command an icon file every time: without one, that command can ask a third party's icon service for the site's address.
9. **In the terminal, `dnf` answers.** At a prompt of a Grassfield session, `dnf` shows the same command with `grassland` and offers to run it. The help for a missing command does it, so a real `dnf`
   (Arch has the package) runs instead when installed. No program named `dnf` is put in `PATH`: a script of the web that looks for one would take this system for Fedora and use Fedora's names. The help for a missing command does nothing outside a Grassfield session: Omarchy's stays as it is.
10. **With the 1.0** (owner, 2026-12-27; the plan first said the 1.1). The security review comes before the merge and the trial of step 8 before the release, so both now
    come before the 1.0.

## Steps

Planned as one pull request each. The owner then asked for all of them in one go: they are one commit each, on one branch.

| Step | What | Done when | R12 |
|---|---|---|---|
| 0 | This ADR, the cahier's rules, the spec | the owner accepts them | no |
| 1 | The shared library; `search`, `info`, `list`, `provides`, `why`, `repo list`, `check-upgrade`, the table of sources, `--json` | Firefox shows its sources; nothing can be installed | no |
| 2 | The root program; `install`, `remove`, `reinstall`, `mark`, `autoremove`, `clean` for Arch's packages; the translation with its app | `ripgrep` and `git` are installed and removed, in the session and over SSH | **yes** |
| 3 | Flathub and web apps: `repo enable`, install, remove, update, `switch`, `permissions`, `webapp` | an app that asks for more access says so before it changes | no |
| 4 | `upgrade`, "update, then install", `needs-restarting`, `channel` | no path leads to a partial upgrade | **yes** |
| 5 | `doctor`, `audit`, `history` and `history undo` | each fault of the spec's table is found on a container made faulty | **yes** (`unlock`) |
| 6 | Fedora's names, groups, `export` and `import`, the help for a missing command, what `dnf` answers, completion, the manual page | the 31 measured names find their package | no |
| 7 | The AUR and Omarchy's setups | neither is ever proposed while off | **yes** |
| 8 | A trial with people who use Fedora, then the release | 4 of 5 people do the 8 tasks of the spec without help | no |

Each step brings its English and French texts, its part of the spec and its tests. Steps 2 to 7 are also run in an Arch container with the real pacman.

## Alternatives

- **An alias or a script over pacman, flatpak and yay.** Quick, but it repeats none of the Store's checks, cannot compare sources and would allow a partial upgrade.
- **Packaging the real `dnf`.** Arch has it, but it manages RPM packages and their database, which this system does not have.
- **Widening the Store's root helper.** One program less, but the polkit action a program of the session can ask for would then install anything.
- **`sudo pacman` run by the command itself.** No new root code, but closing the terminal could cut a transaction (ADR-0037 S6), and the checks would end before pacman starts.
- **The AUR on from the start.** Refused: see June 2026 above.
- **Any third-party repository (`copr`, `config-manager`), `.rpm` and `.deb` files.** Refused: they go around every check. The command explains and looks for the same app.
- **A full-screen interface in the terminal, and system settings in the command.** The Store and Settings are there for that.

## Consequences

- Two root programs install packages, with the same guards written twice: a change to one is made in both, and the vectors fail when they part.
- `grassland` follows Omarchy's commands (`omarchy update`, `omarchy-webapp-install`, `omarchy-pkg-aur-add`): the drift check of each Omarchy release covers them.
- The table of Fedora's names ages. A check run with the upstream drift says which names left Arch's repositories.
- "Update, then install" asks for two passwords in the session, polkit's then `sudo`'s. The command says so before the first.
- Open work this meets: ADR-0107 (the Store by its categories, pull request 238) changes the Store's sources that step 1 moves, so it goes first; the snapshots of
  ADR-0105 (pull request 237), once merged, are where `history undo` sends for an update.

## Checked while it was built (2026-12-27)

In an Arch container with the real pacman, `sudo` and the installed root program (`tests/integration/grassland.sh`): install, remove, `mark`, `autoremove`, `swap`, a wrong password, Ctrl+C during a
download, a lock left by a cut installation, the help for a missing command in bash, fish and zsh, completion in the three, what `dnf` answers, and the table of names against Arch's repositories (260 names, 23 groups, 1,163 commands).

## Not verified

`omarchy update` over SSH; Omarchy's own repository in the table of sources; a Flatpak installed from a session without a display; a real update by
`grassfield-update-run`; the AUR's site and a real build by yay (tried with a stand-in under the Store's real script); the data `arch-audit` reads (its site could not be reached; its format was read from a local copy); whether another product named "Grassland" matters, for the legal review (D1c).
