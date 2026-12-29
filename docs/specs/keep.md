# Commands a person keeps

ADR-0094 D-13: a list of actions that ran becomes a command of the person's own. It runs without a model, always the same way, and it does
nothing that the closed list of `docs/specs/command-palette.md` section 3.9 does not allow. Tests: `tests/unit/tst_searchkept.qml`,
`tests/shell/search_keep.sh` (the real Search, store and services).

## 1. Keep, run, rename, delete
- **Keep as a Command…** (`sys.keep`: "keep", "new command") is offered once a list ran in this session. Under it: what the last list did.
  **Keep…**, under a list that Say ran, does the same (`docs/specs/say.md`), and the name starts with the sentence's own ("work mode: …").
  Search stays open and the field asks for the name; the one row under it says what Return will do. **Escape gives up**, and nothing is
  written.
- The name starts as what the list does, selected, so that typing replaces it; it is one line of at most 80 characters. The name of a command that is there **replaces** that
  command, and the row says so before Return. When renaming, another command's name is refused.
- A kept command is a row of Search like any other: its name, and what it does under it. Its Actions (Tab) are **Rename…** and
  **Delete Command**; both keep Search open.
- **Deleted, it can come back until Search closes**: a row "Bring Back “…”" puts it back as it was, with its keys; not while another command has its name, which the row says. Then the deletion stays (`Kept.qml`, `gone`).
- **All of it runs, or none of it.** Before the first step, Search checks that the apps are installed, that the windows are there (or that an
  earlier step opens their app) and that the computer has what each step sets. If not, a line says which one is missing and nothing is run.
- **Undo All** puts it back like any other list.

## 2. In the file
`commands.json` gets a list `kept`: `[{"id": "kept.<32 hex digits>", "name": …, "steps": […]}]`, 1 to 8 steps.
- A step is a step of section 3.9 and is checked by the same function, with one difference: a window has no address in the file, as it means
  nothing after a restart. The window is that of an app (`app`), or the one in front when the command runs (`"front": true`).
- **Editing the file by hand gives no more than the list allows.** The steps are checked when the file is read and again when they run; one
  step that is not in the list refuses the whole file, which stays as it is, as for every other list of `commands.json`.
- `PRIVACY.md` names what stays there: the commands, the links and the text replacements the person made, until they delete them.
- The Settings app's requests (`addItem`, `updateItem`, `removeItem`) cannot write in `kept`. **Import** adds the kept commands of a file whose
  id is new: nothing of it runs until the person runs it.

## 3. Its keyboard shortcut
- As every command of Search (`docs/specs/command-palette.md`, section 3.10): Tab on it, **Keyboard Shortcut…**, and Settings takes the keys. The line that
  says it was kept says so.
- The key runs the command as its row does, without Search; what is missing is said in Search, which opens for that.
- **Renamed, it keeps its keys**, and the lists of shortcuts show its new name. **Deleted, its keys are free** once Search closes, until when the command can come back. A command taken out of `commands.json` by
  hand leaves its line in `shortcuts.lua`: its key says that it can't run now, and Settings › Keyboard Shortcuts… › Change… turns it off.
