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
`commands.json` gets a list `kept`: `[{"id": "kept.<32 hex digits>", "name": …, "steps": […], "when": …}]`, 1 to 8 steps; `when` only for a command that runs by itself (section 4).
- A step is a step of section 3.9 and is checked by the same function, with one difference: a window has no address in the file, as it means
  nothing after a restart. The window is that of an app (`app`), or the one in front when the command runs (`"front": true`).
- **Editing the file by hand gives no more than the list allows.** The steps are checked when the file is read and again when they run; one
  step that is not in the list refuses the whole file, which stays as it is, as for every other list of `commands.json`.
- `PRIVACY.md` names what stays there: the commands, the links and the text replacements the person made, until they delete them.
- The Settings app's requests (`addItem`, `updateItem`, `removeItem`) cannot write in `kept`. **Import** adds the kept commands of a file whose
  id is new: nothing of it runs until the person runs it, not even by itself (`when` is left out).

## 3. Its keyboard shortcut
- As every command of Search (`docs/specs/command-palette.md`, section 3.10): Tab on it, **Keyboard Shortcut…**, and Settings takes the keys. The line that
  says it was kept says so.
- The key runs the command as its row does, without Search; what is missing is said in Search, which opens for that.
- **Renamed, it keeps its keys**, and the lists of shortcuts show its new name. **Deleted, its keys are free** once Search closes, until when the command can come back. A command taken out of `commands.json` by
  hand leaves its line in `shortcuts.lua`: its key says that it can't run now, and Settings › Keyboard Shortcuts… › Change… turns it off.

## 4. A command that runs by itself (ADR-0123 D-9; `shell/search/When.js`, `ByItself.qml`)
A kept command can have **one** trigger: a time with its days, or a display that is connected or disconnected. It runs the same list, without a model.

- **To set it**: Tab on the command, **Run by Itself…**. The field asks for the time in the person's own words, English or French ("weekdays at 8:30", "le lundi et le jeudi à 18 h", "quand un écran est
  branché"); the row under it says what was understood ("Monday to Friday at 8:30 AM") before Return. A word that is not understood refuses the whole text: nothing is guessed. An hour alone is every day.
- **To read it**: the row of the command says when it runs, before what it does, with a clock in place of the pin. "Automation" or "schedule" typed in Search finds them all.
- **To correct or stop it**: Change When It Runs… (the time comes back in the field, in words that can be edited) and Stop Running by Itself, in the same place. A new name keeps the time.
- **Which lists**: those whose every action can be put back, and those that open an app, a page of Settings or a folder. Not the window in front (nobody chose it at that moment), another track, a memo or a
  picture of the screen. The file is refused when it says otherwise.
- **Never while the session is locked**, and a time that passed meanwhile stays passed: the computer slept, was off, or its session was locked. A minute's grace covers a computer that has just woken. A clock that is set back
  does not run a command twice for the same time.
- **A display** counts once the displays have stayed the same for `search.displaySettleMs`: a dock brings several, and one can go and come back after a sleep. One in the place of another is no change, nor is every display that sleeps
  and comes back.
- **Not over a password sheet, and not in the middle of a list**: while a sheet asks for a password, or a list the person runs still waits for a window, it waits for its end, then runs; a lock that comes meanwhile lets it go.
- **All of it runs, or none of it**, as by hand. Two commands for the same moment run one after the other, in the order of the file.
- **A notice says it each time**: "“Work mode” ran by itself", what it did, and a click on it puts it back, unless another list ran since. One that could not run says what is missing. Under Calm the notice waits in the Feed.
- **Search need not be there**: `shell.qml` has `ByItself.qml` from the first desktop to the end of the session, over the one store of the person's commands (`OwnCommands.qml`), which Search uses too. Search itself is
  destroyed ten minutes after its last use.
- **At rest**: no timer of its own. The minute the menu bar's clock waits for is held while a command has a time, and nothing runs when none has.

Tests: `tests/unit/tst_searchwhen.qml`, `tst_searchkept.qml`; `tests/shell/search_keep.sh`, part `itself` (the real Search, store, services and notices at hours that are given) and `alone` (without Search). Not verified: a real sleep, a real dock.
