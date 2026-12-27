# ADR-0097: Keys that are the person's own: shortcuts, sticky keys, input methods

Status: Accepted (2026-12-26, by the lead's delegation, to be confirmed by the owner; built, not published yet; amended 2026-12-27: the commands of Search) · Number: ADR-0083 until 26 December 2026 · Date: 2026-12-25 · Decider: owner (the second audit of 1.0.0-rc15, A2a-30, A8-18 and A12-01), design by the Settings
lot · Related: ADR-0002 (the bindings), ADR-0007 (the plugin's events), ADR-0031 (the files Settings writes for the session), ADR-0045
(Omarchy's capabilities), ADR-0098 · Touches `config/hypr/grassfield/`, the compositor plugin, the shell's bar and Settings

## Context

Three things a person could not do with their keyboard, though the session had nearly all it takes: change a shortcut (the list was
read-only, and the way was to write Lua), type a shortcut with one finger ("Sticky Keys: not available yet", while xkb's latches do
it), and write Japanese, Chinese or Korean (Omarchy installs the engines and runs fcitx5; Grassfield offered only keyboard layouts of
those names, which write no kanji, and Omarchy's own switch and sign belong to its shell, which does not run here).

## Decision

1. **One's own shortcuts: `shortcuts.lua`,** beside `keyboard.lua`, written by Settings > Keyboard > Keyboard Shortcuts. One line for each
   shortcut that is not Grassfield's any more: the action, the keys it had, the keys it has (none: switched off).
   `config/hypr/grassfield/shortcuts.lua` reads it as text; nothing in it can run, and only keys can come from it. `bind()` of
   `bindings.lua` and `forwarding.lua` ask it for each bind. A line acts only when both the action and its first keys are a bind's, so
   a line of another version changes nothing. A key given to an action is that action's alone, over the ones of the application in
   front and over any new default. The same rules are in `ui/Grassfield/Ui/OwnShortcuts.js`, which writes the file and gives the list in
   Settings, from the binds the compositor really has (`hyprctl binds -j`); the shell's sheet (Super+/) and menus show the keys as they
   are.
   - The keys are pressed together in the box, or ticked (Super, Ctrl, Alt, Shift) and the last one typed alone, which a person who types with
     one finger can do. Hyprland takes most shortcuts before an application sees them, so one that is in use could not be read: while
     the box records, Settings asks the compositor to leave the session's shortcuts aside for its window (amendment of 26 December below).
   - Super, or Ctrl and Alt together, or a function key. A conflict is said before anything is written; the action that had the keys is
     left without, visibly. Copy, Paste and the other commands of the applications, the switchers and the Desktops' numbers keep theirs.
   - Lock, Stop an App and the end of a recording always keep their keys (R-6.14.11): the person's are added to them.
2. **Sticky Keys: an xkb option of Grassfield,** `grassfield:sticky_keys`, in an extension folder of xkeyboard-config
   (`/usr/share/xkeyboard-config.d/grassfield`, read by libxkbcommon 1.13 after whatever rules are in use, Omarchy's in `/etc/xkb`
   included). It changes what the modifier keys do by what they type, so it is the same on every layout, AltGr included.
   `sticky_keys` in `keyboard.lua` has `input.lua` add it to the options in use, only where the definition is installed. The compositor
   plugin says which keys hold (`keys-held`, FR63; it reads the modifiers, never a key), and the menu bar shows them, with a lock on
   those that stay. Slow Keys and Bounce Keys need a filter in the compositor and are still said to be missing.
3. **Input methods: Omarchy's, beside the layouts.** The + of Input Sources offers its five (`omarchy-setup-input`, in Omarchy's terminal,
   since it installs packages). fcitx5's own profile says which ones there are: the shell and Settings read it, `bindings.lua` too, to
   bind Ctrl+Space even with one layout. The keys and the Input menu go through the layouts, then the methods. Which one is on comes
   from Omarchy's reader of fcitx5 (`default/input-methods/indicator.py`), started only while there is a method: fcitx5 sends no signal
   for it. Settings takes one out through fcitx5's controller, two exact calls (`isInputMethodCall`).

## Consequences

- A session without any of the three runs nothing more than before: no process, no option, no event.
- Undo: delete `shortcuts.lua` (or Put All Back); switch Sticky Keys off; Remove in Input Sources (the packages stay installed).
- Super+I, which Omarchy's command names at its end, is the application's here (ADR-0098): the sheet says Ctrl+Space before the terminal opens.
- A new action of Grassfield can be changed as soon as its description is in a group of `Bindings.js`; one bound without `bind()`, or whose
  keys must stay, goes in `OwnShortcuts.FIXED`.

## Amendment 2026-12-26: with ADR-0079 section 6

ADR-0079 (lot 12) had written the same thing in another way: a file of the same name with one name and one chord per line, a reader and a list
of its own, and a recorder in the list of Settings. **Owner decision: one format, one reader, one writer, one screen, the ones of this ADR**, and from
lot 12 what this ADR had not:

- **The recording of the keys** (`ShortcutChangeSheet.qml`, `src/shortcutinhibitor.h`; Q-76): `zwp_keyboard_shortcuts_inhibit_manager_v1`, asked for the
  window of Settings while the box has the keyboard, for ten seconds at most. It cannot stay stuck, which was this ADR's reason to have none: the request goes with the window, with the focus and
  with the program. The ticks stay, as another way and where the compositor does not answer.
- **The three actions that never lose their keys**, in `shortcuts.lua` itself and not only in Settings.
- **The keys of the captures** can change: `system.lua` binds them through `bindings.lua`'s `bind`.
- **The shortcuts of the application in front**, by the menu bridge, beside the list of Super+/.
- **Caps Lock and Super** change places with Ctrl and Alt by xkb's own options (`settings.md`, "Modifier keys and accents").

Lot 12's file was never released. The two formats share the name `shortcuts.lua`: a machine that ran its branch may have one, whose
lines (`name = "CHORD",`) mean nothing here and change nothing; the next change made in Settings writes the file anew.

## Amendment 2026-12-27: the commands of Search

ADR-0067 D-2 had planned keys for each command of Search as a second set of everything: slots in `commands.json`, a file `commands-keys.lua` that
the shell generates, a module of its own that reads it, a recorder in the Actions of Search. This ADR came after it with **one format, one
reader, one writer, one screen**. Owner decision of 27 December: give keys to a kept command (ADR-0094 D-13) and to any command of Search. **They are
lines of `shortcuts.lua`, recorded in Settings**; the slots and the second file are not built, and the list `shortcuts` of
`commands.json` stays read and unused.

- **The line**: `{ "search:<id> <name>", "", "SUPER + CTRL + W" },`. The id is the command's (`^[a-z][a-z0-9.-]{0,63}$`), the name what Search
  calls it, for the lists of shortcuts. The middle is always empty, as Grassfield gives a command no keys, and a command without keys has no line.
  One line for each command. A command whose title follows a state has both titles as its name ("Turn Wi-Fi On / Turn Wi-Fi Off").
- **The way there**: Tab on a command in Search › Keyboard Shortcut…, which opens Settings › Keyboard on that command with the box that takes the
  keys. The rules, the conflicts, the recording and the three actions that keep their keys are those of every other shortcut. In the lists, the commands have
  a group of their own.
- **What the key does**: `bindings.lua` binds it to `gfkey/1 search run <id>`. The shell runs the command by that id through `Commands.run`, as
  its row does, and **only if the person's file has a line for that id**: the request gives a program nothing that `shortcuts.lua` does not. It is refused
  under the lock and under a password sheet, but a request to lock never is: the key of Lock Screen asks the security process itself, as Super+Ctrl+Q
  does. Search does not open, unless the command answers there or cannot run now, which is then said.
- **What the person named** (a kept command, a Mise en Place, a layout) keeps its keys under a new name, and loses them when it is deleted: a later one
  may get its id. For these two the shell changes that line of the file and leaves every other as it is (`OwnShortcuts.renamed`). It is the one exception to
  "Settings writes it"; each of the two reads the file again just before it writes.
- **Left out**: scripts (their approval is not connected), the rows made of the words typed ("volume 40"), the menus of the active app, whose items have no
  lasting name (ADR-0094 D-14). Put All Back removes the commands' keys with the others: Grassfield has none for them.

What changes for security against ADR-0067 D-2, which let "no title, id or user text reach Hyprland": the id does, as the argument of the event, and
the name does, as the description of the bind. Both come from a line read as text by a fixed pattern (no quote, no backslash, no control character) and
are never run; the shell checks the id again (`Shortcuts.js`, `command`). Any program of the person can also ask Settings to open that box, with a name of its
choice: the box writes the id beside the name and ticks no key, so that a letter typed at that moment is no shortcut. **Dedicated review R12 required.**
