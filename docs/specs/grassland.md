# `grassland` spec · apps-engineer, platform-engineer, security-engineer · ADR-0108 (Accepted)

Status: built for the 1.0, steps 1 to 7 (the number in brackets is the ADR's step). The trial of step 8 and the security review (R12) of steps 2, 4, 5 and 7 are still to be done. Reasons, measures and steps: `docs/decisions/ADR-0108-grassland.md`. Rules: cahier des charges § 6.17. The sources, the plan
checks and the installs are the Store's (`docs/specs/store.md`); the system's update is the one of `docs/specs/updates.md`.

## Purpose and non-goals

Purpose: a person who comes from Fedora installs, updates, looks for and removes software with the gestures they have, sees where each thing comes from, and chooses.

Non-goals: any third-party repository; `.rpm` and `.deb` files; a full-screen interface (the Store); system settings (Settings); replacing pacman for whoever wants it.

## The form

- **GL1.** [1] `grassland [options] <command> [names]`, with `dnf`'s global options where they mean something: `-y`, `--assumeno`, `-q`, `--refresh`, `--from-repo=`, `-x`, `--downloadonly`, `--color=`, `--help`,
  `--version`. An option of `dnf` with no meaning here is named and refused, never ignored in silence.
- **GL2.** [1] Texts are English in the source and complete in French, in the person's language. A question takes `y`, `yes`, `o` and `oui` in both. The capital letter is the default: No whenever something changes.
- **GL3.** [1] Without a terminal to answer in, a question is a no: nothing changes, exit 1. `-y` answers yes to "Continue?" and takes the recommended source. It never answers for the AUR, for a name found by
  likeness (an app's title), whether it comes or goes, for one of several installed packages that a name means, for a Flatpak that asks for more access, nor for an update of the whole system that was not asked for (GL29, GL30, GL34) or that also builds from the AUR (GL28): those stop, exit 1, and say which command to type.
  A question reads what is typed after it: keys typed ahead are dropped. A choice takes the number or the name shown beside it (`flathub`); what is not understood is said, with what to type.
- **GL3b.** [2] What was shown is what is done. Once nothing waits for a person and Omarchy's update lock is held, the plan is read again (the packages to install, remove, swap or build, their names and versions; for a removal, nothing more than was shown).
  When it is another one, because another terminal renewed the lists or changed a package meanwhile, nothing is done, and the command says to type it again. `mark` asks nothing, and `clean` has no list of packages to compare.
- **GL4.** [1] No information by colour alone; `NO_COLOR` and a pipe give plain text. Third-party text loses its control and bidirectional characters. pacman's databases carry no signature, so a plan is refused when a version in it is not
  1 to 128 letters, digits and `:._+~-`, the update helper's rule. A table fits 80 columns, in French too.
- **GL5.** [2] Progress is one line that fills, the horizon line, always with a number; while there is nothing to count yet, the words of the step alone, never cut by an empty bar. In a pipe it is one line of text per stage.
- **GL6.** [1] Exit codes: 0 done; 1 refused, failed or answered no, or something found that needs the person (`doctor`, `needs-restarting`); 2 a command that is not understood; 100 `check-upgrade` when there are updates (as `dnf` documents it); 130 stopped by Ctrl+C before anything changed.
  Once a command has changed something, nothing it says afterwards claims that nothing was changed, and a stop is 1: Ctrl+C at a question is then a No, so that a restart that waits is still said.
- **GL7.** [1] `--json` on the commands that read prints one document, `"version": 1`, and nothing else on the standard output. Fields are added, never renamed.
- **GL8.** [1] It refuses to run as root and says why: Flatpaks and settings belong to the person; it asks for the password itself.
- **GL9.** [1] A search answers in one second or less once its index is in the cache. Flathub's list (12 MB compressed) is indexed, not read again each time.
- **GL10.** [1] In a dev session (ADR-0019) it reads the fixtures of the Store and starts no `sudo`, pkexec, flatpak or Omarchy command.

## Finding and choosing

- **GL11.** [1] A name is looked for in this order, the first that answers wins: Arch's package of that exact name; the same in lower case; Fedora's table and rules [6]; what a package provides; an app by its id or its name. When several
  packages provide it (`mariadb-server`), it asks. Nothing found: the package of a command (`convert`), else the nearest among the names of Arch and Fedora and the apps' titles, never chosen for the person. A path of the system (`/usr/bin/convert`) is sent to `provides`.
- **GL12.** [1] `install` shows a table: number, source, version, size to download, what to know (recommended; isolated; verified; already installed). A source that is off or offline is one line under the table, with the command that turns it on.
- **GL13.** [1] Copies are one app when their ids are equal (with or without `.desktop`), when their entries are, or when the signed catalogue says so. Never by name alone. Which app a package is comes from Arch's list of apps: once Flathub is on, `install`, `info` and `switch` fetch it when this computer has none, as the Store does (`store.md` SR27b). Without it they say that Flathub's copy cannot be known, not that there is none.
- **GL14.** [1] Recommended: the source already installed, else Arch's repositories and Omarchy's, else Flathub. Never the AUR. Omarchy's setups are listed when the catalogue has one, and never recommended here [7].
- **GL15.** [2] The plan follows the choice: what is added, with sizes and totals, then "Continue? [y/N]". For a Flatpak, what it can reach comes first [3].

Example, on the fixture of the tests (there Flathub's size is not known; on a computer it is asked of Flathub):

```
$ grassland install firefox
Firefox: Fast, Private & Safe Web Browser
   Source   Version    Download
1  Arch     162.0.2-1   92.8 MB  recommended
2  Flathub  162.0.2              isolated, verified
Source [1]: 1
To install  Version    Source  Download
firefox     162.0.2-1  Arch     92.8 MB
Also installed, because they are needed (1):
  dbus
To download: 94.9 MB. On the disk: 331.5 MB.
Continue? [y/N]:
```

## Arch's packages

- **GL16.** [2] The checks run as the person first: no update left unfinished, pacman's lock and Omarchy's update lock free, a plan that changes no installed package, files the mirror still has, enough room. Root checks again that no update is left unfinished, pacman's lock and the plan.
  pacman's lock with no pacman running is one that an installation cut in the middle left: said at once, with `doctor`, without the minute's wait.
  Omarchy's update lock is a file of the person's, so the command alone takes it, and holds it while the root program works.
  When packages are in each other's way, pacman says it only once it is root; the command reads it in the lists before any download, and gives `swap`.
- **GL17.** [2] `/usr/lib/grassfield/grassland-helper <verb> <operation id> [names]`, started by `sudo` (R12). Verbs: `install`, `download`, `reinstall`, `remove`, `swap`, `mark-user`, `mark-dependency`, `clean`, `clean-all`, `unlock` [5]. It accepts exact names of the
  configured repositories, never a file, an address, a pattern or an option. It takes the same lock as `grassfield-store-helper`, so the two never run together; it does not look at Omarchy's update lock (GL16). What it downloaded is what it installs: it reads the plan again after the download, and refuses
  (code 5) when a name or a version changed. Its files are the Store's:
  `/run/grassfield-store/<op>.log`, `.changing` once pacman changes packages, `.exit` with the code.
- **GL18.** [2] An app comes with its translation and its dictionary, by the Store's rule (ADR-0037, amendment of 25 December 2026). `--no-translation` leaves them out.
- **GL19.** [2] `remove` lists what goes: the package, what nothing else needs, and, as `dnf` does, what needs it. Each name is checked against the packages never removed, and given to the root program by name: never a blind cascade.
  The system's, Omarchy's and Grassfield's packages are refused with the reason, as in the Store.
- **GL20.** [2] A package already there as a dependency and asked for by name becomes the person's own, so `autoremove` keeps it.
- **GL21.** [2] Ctrl+C stops a download, and nothing has changed. Once pacman changes packages, the command says that it goes on to the end; closing the terminal does not stop it.
- **GL21b.** [2] `swap <old> <new>`: when the two cannot live together, pacman replaces one by the other in one change, and nothing else leaves. When they can, the new one is installed, then the old one leaves with what nothing else needs, which is
  listed before the question. It is refused, before anything changes, when the new one is in the way of a third package, whichever of the two says so (read again after the download), when something needs the old one and the new one does not provide it, or when a package never removed would leave. `download` brings the package's file, and its signature, checked by pacman, to this folder and changes nothing installed.

## Flathub and web apps

- **GL22.** [3] `repo enable flathub` installs `flatpak` when it is missing, adds Flathub to the person's own installation, and writes `store.sources.flathub` with the Store's rules (SD20). It is offered once, at the first `install` a person can answer.
- **GL23.** [3] Install, remove and update are the Store's (`docs/specs/store.md`): as the person, no password, unused runtimes taken away, the app's data kept and its place said.
- **GL24.** [3] An update that lets an app reach more is asked for on its own. `permissions <app>` lists what an app can reach in ADR-0049's words, for a Flatpak; for any other package it says that it is not isolated.
- **GL25.** [3] `switch <app> --to <source>` installs the new copy, checks it, then removes the former. It says before that settings, history and bookmarks stay with the former copy, gives both places, and deletes neither. A failure keeps the former copy. The
  default browser follows only after a yes.
- **GL26.** [3] `webapp <address>` accepts https only, shows the name and icon it will use, and calls `omarchy-webapp-install` with an icon file every time: the site's own, else Grassfield's generic one (`/usr/share/grassfield/store/web-app.png`). The name offered is the part of the page's title that the address holds, else its shortest part. `remove` takes a web app's name too.

## Updates

- **GL27.** [4] `upgrade`: the system, then Flathub's apps, then the AUR's when it is on. `update` and `up` are the same command.
- **GL28.** [4] In a Grassfield session it starts `/usr/lib/grassfield/grassfield-update-run` and follows its state; the password sheet is the desktop's. When that run needs a terminal, and everywhere else, it asks, then runs `omarchy-update` here. That update has a step that builds the AUR's new versions of
  every package no repository has, without a question and whether the AUR is on in Grassfield or not: when there are such packages, they are named and the question is one `-y` does not answer; when one of them has a name of Grassfield's or Omarchy's and the AUR has a newer one, it does not start (GL45b; when the AUR does not answer, a sentence says that this could not be checked, and the person's yes decides). The first Ctrl+C asks the run to stop, which it does only before pacman changes packages; the second leaves it running and says so.
  They wait for nothing of the system's: when its update fails they are asked about all the same, and when the person says No to it nothing more is asked.
  Flathub's apps are listed, then asked for in one question; an app that asks for more access has its own, and a yes to it is no yes to the others.
- **GL29.** [4] `upgrade <names>`: Flatpaks are updated alone. For a package of a repository it says that Arch updates the whole system together, and offers that.
- **GL30.** [4] An install the system is too old for offers "Update, then install" (ADR-0080), and says that two passwords will be asked for. After the update everything that was asked for follows, the apps of Flathub, the AUR's and the setups too, with the same options. Not offered to `--downloadonly`.
  When the update brings nothing that helps, because the servers do not have the files yet, it says so and to try again later, not to update once more.
- **GL31.** [4] `needs-restarting` says "restart", "log out" or "nothing to do", with the reason, from the marks Updates reads (U14) and from the kernel in use, whose modules an update takes away. Exit 1 when something is needed. `-r`: only whether to restart, as `dnf`.
- **GL32.** [4] `channel` prints Grassfield's channel; `channel stable`, `channel beta`, `channel off` and `channel repair` ask, then call `grassfield-channel-set`, with `--sudo` outside the session.

## Care

- **GL33.** [1] `why <package>`: installed by the person or needed by what, from which source, when, its size, and what would leave with it.
- **GL34.** [5] `doctor` reads everything, then gives one line per fault with its remedy, and asks before each. `-y` answers, except when the remedy is an update of the whole system (GL3). Exit 1 while a fault remains.

  | Fault | Remedy it offers |
  |---|---|
  | An update that did not finish | `grassland upgrade` |
  | pacman's lock, held by no process | `unlock`: the root program checks again that no process holds it, removes it, then checks pacman's database. The Store still never removes it |
  | Grassfield's repository missing or doubled | `grassland channel repair` |
  | No server of a source answers (the first three are asked) | says which source; for Grassfield's own, updating without it (U47) |
  | Less room than an update needs | `clean`, `autoremove`, the largest packages |
  | Packages that miss something they need | `grassland upgrade` |
  | Files missing from an installed package | `reinstall`, or `upgrade` when the repositories have moved on. A file this person may not look at is not missing |
  | A Flatpak without its runtime, a damaged installation | `flatpak repair --user` |
  | The last update could not prepare the start-up files | first of all: do not restart; Settings › Updates |
  | Packages from no repository | listed, not counted as a fault; removes nothing by itself |
  | Something else | `grassfield-report`, which the person reads before sharing |

- **GL35.** [5] `audit` runs `arch-audit` when installed and gives, per package: the flaw's number, how serious it is, and whether an update repairs it. Not installed: offers to install it. The gravest first; `audit <names>` for some packages only. It says that it covers Arch's packages, not Flathub's or the AUR's.
- **GL36.** [5] `history` reads pacman's log and Flatpak's history: number, day, what, how many. `history info N` lists the names. `history undo last` is for the last thing done: when that came from Flathub, which has no number, it changes nothing and gives the command that takes it back. `history undo N` takes back an install or a removal through the ordinary plan, with today's versions, and says so. For an update it
  sends to the system's snapshots (ADR-0105), in Settings › Updates, System Snapshots…, or in the start-up menu: packages are never brought back one by one. A change is a transaction of pacman's that changed something; its number counts from the start of the log.
- **GL37.** [2] `clean` removes downloaded packages that are not installed any more. `clean all` empties the cache, after a question that says it is also what a repair reads.

## Fedora's habits

- **GL38.** [6] The table of names is data of the package (`packaging/store/fedora-names.json`, checked by `scripts/dev/fedora-names.py`), one Fedora name to one Arch name or several with a question, each checked against Arch's repositories. Rules: `<name>-devel` is `<name>` (the headers are in it), `python3-<name>` is
  `python-<name>`, `kernel-devel` is the headers of the kernel in use, a group `@name` is the package or packages the table gives (`@development-tools`: `base-devel`). The answer says it: "httpd is called apache on Arch."
- **GL39.** [6] `export [file]` writes a text the person can read, one line for each thing, "source name" (on the terminal without a file; never over a file that is there): the packages they chose with their source, the Flatpaks, the web apps. No version, nothing of Omarchy's or Grassfield's own, no user name or path; it says that web apps show the sites one uses.
  `import` shows what is there already, what is new and what no longer exists, then installs source by source. Each AUR package is asked for on its own; a source is never turned on in silence, not even by `-y`. A line that is no source and name
  stops it before anything is installed.
- **GL40.** [6] A command that is not there, in an interactive bash or fish of a Grassfield session: "ffmpeg is not installed. To install it: grassland install ffmpeg". One line, from data on this computer, no network, no question, never in a script, exit 127 as before.
  A name nobody knows keeps the shell's own words. The files are in `packaging/store/shell/`; a handler that is there already, the person's or another package's, is left alone.
- **GL41.** [6] `dnf` typed at a prompt of a Grassfield session shows the command with `grassland` and offers to run it. The help for a missing command answers it (GL40), so the real `dnf`, when it is installed, runs with nothing added, and no program named
  `dnf` is in `PATH`: the installation scripts of the web look for one to know Fedora, and would take this system for it.
- **GL42.** [6] Completion for bash, zsh and fish, from data on this computer (`packaging/store/shell/`, which ask `grassland --complete`; a name is put on the line quoted, since a web app's is what a site or a person chose); a manual page in English and French (`packaging/store/man/`); `grassland help <command>` with two examples each.

## The AUR and Omarchy's setups

- **GL43.** [7] `repo enable aur` explains in three sentences what the AUR is, and asks. Off: no result mentions it, and nothing is asked of its site but one thing: before Omarchy's own update, whether a package of
  this computer that has a name of Grassfield's or Omarchy's and comes from no repository has a newer version there (GL28). Those names alone are sent.
- **GL44.** [7] Every AUR install shows who maintains the package, whether that is still who created it, its last change, its votes, whether it is out of date or orphaned, what will be built, and offers the build script. It says that the package's install script runs as root, and that the build script shown is the PKGBUILD alone. When the AUR stops answering before all of this is
  read, for an install or an update, nothing is built. What it shows is asked of
  the AUR at that moment, never read from the answers kept for an hour. The question's default is No and `-y` does not answer it.
  An orphaned package, or one that changed hands or changed in the last 14 days, says so first; so does each package of the AUR that it needs. Anyone may publish there, so a name of the system's, Omarchy's
  or Grassfield's is refused.
- **GL45.** [7] It runs `grassfield-store-run` in this terminal, with the Store's pins, refusals and codes (ADR-0037 b.2). The same path runs Omarchy's setups (`--from-repo=setup`), which the signed catalogue names; `-y` answers for those.
  Before a recipe of the AUR runs, for an install or an update, `sudo -k` drops the ticket of this terminal: a password given a moment ago for Arch's packages is not the recipe's to use. yay asks again. `sudo -k` runs again when it is over, and after Omarchy's own update, so what comes next in the terminal does not get that one. Between the two, see "Known limits".
- **GL45b.** [7] The AUR's updates come together, by `omarchy-update-aur-pkgs`, after the same warnings and a question that `-y` does not answer. That command updates every package no repository has, so the list has all of them, whatever their name, with what their new
  versions need besides (from the AUR and from Arch, read as for an install); it says when that could not be read whole. When one has a name of Grassfield's or Omarchy's (their repository is off or missing), it is somebody else's package: nothing is updated from
  the AUR, and it says how to put the source back. A package whose version there is not read here (a character other than letters, digits
  and `:._+~-`, or more than 64) is listed all the same, with the version `?` and a line that says so, unless it is clearly not newer. As an install, it does not start while an update of the system is unfinished, nor when what they need would change an installed
  package. When the AUR does not answer, nothing is updated and nothing is called up to date. `repo disable aur` removes nothing, names what comes from no repository, and says that Omarchy's own update still updates it.

## Every command of `dnf`

Read from `dnf5` 5.2.18 (Fedora 43). "Explained" is one or two sentences and the command to type instead, exit 1.

| `dnf` | Here |
|---|---|
| `install` `in`, `remove` `rm`, `reinstall` `rei`, `search` `se`, `list` `ls`, `info` `if`, `provides`, `mark`, `autoremove`, `clean` | the same gesture |
| `upgrade` `up` `update`, `check-upgrade` `check-update` | GL27 to GL29 |
| `repo` `repolist` `repoinfo` | `list`, `info`, and `enable` or `disable` for Flathub and the AUR |
| `history` | `list`, `info`, `undo`; `redo`, `rollback` and `store` explained |
| `group` `grp`, `environment` | `list`, `info`, `install`, from the table of names |
| `needs-restarting` | GL31 |
| `check` | `doctor` |
| `advisory` `updateinfo` | `audit` |
| `leaves`, `repoquery` `rq` | `leaves` lists what nothing needs; `repoquery` takes `-l`, `--requires`, `--whatrequires`; its other options explained |
| `swap` | one package for another, in one plan; `switch` for another source |
| `replay` | `import` |
| `download`, `changelog` | the package file in this folder; the app's release notes when its data has them |
| `makecache` `mc` | explained: the lists are refreshed with the system |
| `copr` | explained: the AUR is the nearest, and why it is off |
| `config-manager`, `versionlock`, `module`, `do` | explained |
| `downgrade` `dg`, `distro-sync` `dsync`, `upgrade-minimal` | explained: the snapshots |
| `system-upgrade`, `offline`, `offline-upgrade`, `offline-distrosync` | explained: there is no next version to go to, the system moves on with each update |
| `builddep` `build-dep`, `debuginfo-install`, `repoclosure`, `repomanage`, `reposync` | explained: tools for making packages |

Grassfield's own: `why`, `doctor`, `audit`, `switch`, `permissions`, `webapp`, `channel`, `export`, `import`.

## Refusals

| Case | What happens |
|---|---|
| Another installation or an update runs | waits up to one minute, says for what, then exit 1 |
| The last update did not finish | nothing is installed; offers `upgrade` |
| A plan would change an installed package | nothing; "update, then install" |
| A file (`./x.rpm`, `./x.deb`, `./x.pkg.tar.zst`) or an address | explained; looks for the app of that name |
| A package that is never removed | refused, with whose it is |
| Offline | what is on this computer still answers (`list`, `info`, `why`, `history`); the rest says it is offline |
| `sudo` refuses, or a wrong password | nothing changed; exit 1 |

## Tests

| What | How | Step |
|---|---|---|
| Names, matching, ranking, plans, refusals | unit tests on the Store's fixtures | 1, 2, 6 |
| Every line of the table above answers, exit code included | a fixture of the names of `dnf --help`; no name may give "unknown command" | 1, then 6 |
| Whole commands: words, exit codes, what is asked of the root program | the command in the test's process, on `tests/fixtures/grassland/` | 2 to 5 |
| The root program: arguments, refusals, the list never removed, a cut terminal | `tests/shell/grassland_helper.sh` on the whole script, and `tests/integration/grassland.sh`, an Arch container with the real pacman and `sudo` | 2, 5 |
| Flatpak, `switch`, web apps, updates, `doctor`, the AUR, setups | the fixture's flatpak, runner, AUR and Omarchy, one fault at a time; a person's answers through a pseudo-terminal | 3 to 7 |
| What another terminal changes while a question waits, or during the download | one change at a time: the lists, a version, a package that is gone; nothing may be done | 2, 7 |
| Partial upgrades | a system whose lists are newer than its packages: every command refuses | 2, 4 |
| The files of the shells: a name that is code stays a name, a handler that is there stays, `dnf` | `tests/shell/grassland_shells.sh`, in bash, fish and zsh | 6 |
| French, no colour, no terminal, `--json` | the outputs compared with the files of `tests/unit/grassland/kept/`; `GRASSLAND_KEEP=1` writes them again | each |
| 80 columns, in French | the same commands in a terminal of that width: no line is longer | each |

**The trial** [8], five people who use Fedora, no help, no documentation: install Firefox from the source of their choice; install `httpd`; find which package gives the command `convert`; update the computer; remove an app; say why a package is there; undo an install; move an app from Arch
to Flathub. Passed when four of the five do all eight, and nobody has typed `pacman`. How it is run: `docs/testing/grassland-trial.md`.

## Known limits

- One package of a repository cannot be updated alone, and a former version cannot be installed alone: it is how Arch works.
- An Omarchy setup is removed in the Store, which runs Omarchy's own removal; `remove` takes its packages only.
- A package that no repository of the system has is labelled AUR in the lists: pacman does not record where it came from, and it may have been built by hand.
- Data does not follow an app from one source to another.
- The lists of the repositories are as old as the last system update: a very recent package appears after `upgrade`.
- `sudo dnf …` answers "command not found": `sudo` looks for commands itself. So does `dnf` in a script, on purpose (GL41), and where a handler of the person's own is in place.
- A recipe of the AUR runs in the terminal where yay asks for the password, so it can use a password given there while it runs: the one given for the package built before it, or for its own. It is yay's own way, the Store's too. A package of the AUR that was agreed to also runs its install
  script as root in any case: the yes is what protects, not the ticket.
- A package that the repositories drop during Omarchy's own update (GL28) comes from no repository from then on, and the same run's later step takes its new version from the AUR when there is one: it was not in the list a person agreed to. The next
  update names it. `grassland upgrade` in a Grassfield session has no such step.
- Between the plan read again (GL3b) and the root program's own reading, `sudo` may wait for the password: a list renewed then is seen by the root program's checks (no package changed, no update unfinished), not compared with what was shown.
- The missing-command help needs `bash-completion` in bash; zsh takes one line in the person's own file, which `grassland help zsh` gives.
