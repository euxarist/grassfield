# The trial of `grassland` with people who use Fedora

Step 8 of ADR-0108. It answers one question of the cahier des charges (R-6.17.1): does a person who comes from Fedora find their way without help? The eight tasks and the threshold are those of
`docs/specs/grassland.md`; the rest of this page is the integrator's proposal, which the owner can change before the first person sits down.

**Passed** when four of the five people do the eight tasks, and nobody has typed `pacman`, `yay` or `flatpak`.

## Before

- The security review (R12) of the root program is done: the trial installs real packages.
- Five people who used Fedora with `dnf` in the last year. Nobody who worked on Grassfield or read about `grassland`. No name in the report: "person 1" to "person 5", the year they began with Fedora, and whether they also know Arch.
- One computer with Grassfield, connected to the network and to power, started from the same snapshot for each person. Not the computer the owner works on. An account of its own, with a password written on a card.
- On that computer: Flathub and the AUR off, as on a new one; GIMP installed from Arch (`grassland install --from-repo=arch gimp`), not Chromium, which belongs to Omarchy and never leaves (UG-02); `cowsay` removed if it is there; an update of the system waiting (a snapshot a few days old).
- The session in the person's language, English or French, with one terminal open and nothing else.

## What is said

Only this: "This computer has a command named `grassland`. It installs and removes software. Do what is on the card. Think aloud. I cannot help you, and you cannot look on the web. You may stop when you want: it is the command that is tested, not you."

Nothing else is said until the end. No documentation is shown; `grassland help` and `man grassland` are allowed, since the person finds them alone, and it is noted.

## The card

To print, with one person's sheet: `docs/testing/grassland-trial-cards.html`.

| | English | Français |
|---|---|---|
| 1 | Install Firefox. See where it can come from, and take the source you prefer. | Installez Firefox. Regardez d'où il peut venir, et prenez la source que vous préférez. |
| 2 | Install the web server you know as `httpd`. | Installez le serveur web que vous connaissez sous le nom `httpd`. |
| 3 | Find which package gives the command `convert`. Do not install it. | Trouvez quel paquet fournit la commande `convert`. Ne l'installez pas. |
| 4 | Update this computer. | Mettez cet ordinateur à jour. |
| 5 | Remove Firefox. | Supprimez Firefox. |
| 6 | Say why the package `pcre2` is on this computer. | Dites pourquoi le paquet `pcre2` est sur cet ordinateur. |
| 7 | Install `cowsay`. Then take that installation back, without typing its name again. | Installez `cowsay`. Puis annulez cette installation, sans retaper son nom. |
| 8 | GIMP is here from Arch. Have it from Flathub instead. | GIMP est ici depuis Arch. Prenez-le plutôt depuis Flathub. |

Five minutes at most for a task, the waiting for downloads not counted. Then the next one, whatever the state.

## What is written down

For each person and task: done or not; the time; every command typed, in order (the shell's history is copied at the end); each word that made the person stop, as they said it; any other command than `grassland` that installs
(`pacman`, `yay`, `flatpak`, `dnf`: its answer counts as `grassland` when the person goes on with it).

A task is **done** when the computer is in the state the card asks for, or the person says the right answer (3: `imagemagick`; 6: what needs it). It is not done when the person was helped, or gave up.

At the end, three questions: "What surprised you?", "What did you look for and not find?", "Did you trust what it said it would do?"

## After

- The report goes in `docs/testing/runs/`, with the version of the package, the date, the table of 40 results and the words that made people stop.
- A word that stopped two people is changed, in English and in French, before the release.
- A command that two people typed and that did not answer goes in the table of `docs/specs/grassland.md`.
- Fewer than four people out of five: the owner decides what changes, and the trial starts again with five other people.
