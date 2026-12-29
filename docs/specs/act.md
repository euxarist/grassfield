# Act: the person's own agent, through a closed list

ADR-0094 D-4 to D-7. An agent the person runs (Claude Code, Codex…) reaches this session through `packaging/bin/grassfield-mcp`, and only for what
is in the list. **Off by default** (`agents.enabled`). It is another path than Ask: nothing here sends a text to a model.

What it does not protect against is in ADR-0094 D-7: an agent with a shell of its own can already do more, and any program of the same user can
give any name.

## 1. The channel (slice 7.1, built)
`shell/agent/AgentLink.qml`, `AgentLink.js`; the class `Channel` of `grassfield-mcp`.

1. The program makes a one-time socket, `$XDG_RUNTIME_DIR/grassfield/agent/<random>.sock` (0600, in a 0700 folder), and calls `agent open <id> <socket>`
   through `qs ipc`.
2. The shell answers at once: `off` (first of all: a session without agents says nothing else), `locked`, `refused` (not the program's form), `busy`
   (eight channels are open) or `accepted`.
3. Accepted, it connects. The program removes the socket's file, writes who it is, and the shell says that it is ready:

```
program  {"hello": "<id>", "name": "Claude Code"}
shell    {"ready": 1, "next": "<next>"}
program  {"n": 1, "after": "<next>", "tool": "…", "args": {…}}
shell    {"n": 1, "result": {…}, "next": "<next>"}      or  {"n": 1, "error": "unknown", "next": "<next>"}
program  {"cancel": 1}                (the agent gave the request up before the person answered; it is answered `cancelled`)
```

- One JSON object per line, in ASCII, 8,192 characters at most. **Anything else closes the channel**: another field, another type, a line that does
  not end, no first line within 2 s.
- **One request at a time.** Each repeats the `next` (8 random hex digits) of the answer before it: a request sent before that answer, or by a program
  that does not read its answers, closes the channel. No more than one answer is ever unread, so the shell keeps none for a program that does not read.
- **Eight lines a second at most** (`MAX_PER_SECOND`), requests and `cancel` alike, with an agreement or without: one more closes the channel.
  `grassfield-mcp` leaves 0.25 s between two requests.
- **The channel ends** with the program, when the session locks, when the switch is turned off, and with the shell. A program opens another one
  when it needs it.
- The name is shown to the person as "a program that calls itself “…”": one line of 64 characters at most, without quotation marks (it could end its
  own) or what looks like one (double primes, gershayim, the ditto mark, two apostrophes), without what does not draw (blank letters, joiners,
  variation selectors, tags) or reorders the text, and with three combining marks on a letter at most, four in Burmese, which writes them
  (`shell/agent/Marks.js`: the marks of every script).
- The journal says that a channel opened or closed and how many are open, and one line for each change or refusal: the name the program gave, the
  tool, and `done`, `failed`, `declined` or `unanswered`. Never the values, a window or its app.

| Error | What it means |
|---|---|
| `unknown` | the tool is not in the list |
| `arguments` | an argument is missing, is not one of the tool's, or has a value that is not in the list |
| `locked` | the session is locked |
| `declined` | the person did not allow it, now or in the time after they refused this program (section 4) |
| `paused` | the person is asked for no program for now, after a refusal or requests given up (section 4): try again later |
| `unanswered` | the person did not answer in 30 s |
| `cancelled` | the program gave this request up |
| `later` | another request or popup, Search, Apps or the Overview is open, or a sheet that asks for a password: the person was not asked |
| `window` | no window has this handle on this channel, or it is another application's by now |
| `often` | the look of the whole screen changed less than a second ago: ask again in a second |
| `unavailable` | this computer cannot do it now (no sound output, no player, no Night Light, no plugin) |
| `failed` | the step was refused where it is done |

`grassfield-mcp --check` opens a channel, says in words what the session answered, and closes it.

## 2. The program an agent starts (slice 7.2, built)
`grassfield-mcp` is a Model Context Protocol server over standard input and output, one JSON message per line. The agent starts it; it opens the
channel when a tool is called for the first time, keeps it, and opens it again if the shell ended it (the lock, a restart).

- **Both forms of the protocol**: revision 2026-07-28 (`server/discover`; each request carries its version) and the four before it (`initialize`).
  Tools only: no resource, prompt or notification.
- The list of tools is the same whether or not the switch is on. A refusal is said when a tool is called, in words the model reads: the switch is
  off, the session is locked, Grassfield is not running.
- An agent may start its servers with a few variables only (Codex does). Without `XDG_RUNTIME_DIR` the program takes `/run/user/<uid>`; without
  `WAYLAND_DISPLAY` it asks Quickshell for the shell of any display, by the package's path.

## 3. The tools
`shell/agent/Tools.js` is the shell's list; `grassfield-mcp` describes the same one to the agent, and `agent_link.sh` compares them. The shell answers
from its own, whatever the program says.

| Tool | Arguments | What it does | Class |
|---|---|---|---|
| `read_desktop` | none | answers `appearance` (light, dark, auto), `dark_now`, `volume` (0 to 100), `muted`, `calm`, `calm_until`, `night_light`, `wifi` (on or off) | Read: the switch is enough |
| `list_windows` | none | answers each window's handle, app and display. **Never a title**: it names documents | Ask first |
| `set_appearance` | `appearance`: light, dark, auto | | Ask first |
| `step_volume` | `direction`: up, down | 5 per cent, as a volume key: up gives a muted output its sound back, down leaves it silent; never a level | Ask first |
| `set_muted` | `muted` | | Ask first |
| `control_media` | `action`: play, pause, next, previous | | Ask first |
| `set_calm` | `calm`: on, off, hour, tomorrow | | Ask first |
| `set_night_light` | `on` | | Ask first |
| `place_window` | `window`, `place` (the Window menu's) | | Ask first |
| `arrange_windows` | `window`, `layout` (the Window menu's) | | Ask first |
| `minimize_window` | `window` | | Ask first |

- A state the computer does not have is `null`. `shell/agent/Desktop.qml` holds all that `read_desktop` gives: no network name, window, file, app or
  clipboard.
- **A tool sets a state and never toggles one.** Each change is a step of the closed list of Search (`docs/specs/command-palette.md` section 3.9), set
  by `Steps.apply`, with Search open or not. Nothing opens an app, a link, a page or a file.
- **What is so already is not asked**: a change to a state `read_desktop` gives, that changes nothing, answers `changed: false`.
- **The look of the whole screen changes at most once a second**, `set_appearance` and `set_night_light` together, for all the channels, with an
  agreement too: more than three such changes a second can harm (WCAG 2.3.1). One that comes too soon answers `often`.
- **A handle** (`w` and 8 random hex digits) is made by `list_windows`, stays with its window, and is valid on that channel only: an agent's memory
  of an earlier one names nothing. A handle stands for one window, by its address and its application. It names nothing from the moment that window
  closes, even when another window of the same application opens at the same address, which gets a handle of its own; `list_windows` gives none
  of the former ones again. A call, and the person's answer, look at that.

## 4. The person's agreement (slice 7.3, built)
`shell/agent/Agreement.qml`; the panel is `shell/overlay/AgentRequestPanel.qml`, popup kind `agentRequest`, an alert (`docs/design-system.md` section
12.10). **The shell asks, not the program**, before the first call of the class "Ask first".

- **It says** what will happen, in the words of the command in Search ("Turn Calm On"; for a window, its app), and who asks: "A program that calls
  itself “Claude Code”". Then what an agreement that lasts would cover.
- **Don't Allow** is the default. It is also what Esc, a click outside, another popup in its place, the lock, and 30 s without an answer mean. **Allow
  Once**: this call. **Allow Until It Closes**: every tool, on this channel; the panel says that this can be days. There is no "Always".
- **Return and Space answer Don't Allow** until the person moves the focus (Tab goes down the buttons, and round). Esc always refuses.
- **What is typed for another window counts for nothing**, when the panel appears or at any time after (`ui/Grassfield/Ui/AnswerGuard.qml`, with
  `panel.alertArmMs`, 500 ms). Nothing answers or moves in the first 500 ms, nor within 500 ms of a key typed meanwhile. Later, any key that is not the
  panel's own (Tab, an arrow, Return, Space, Esc) starts that time again and puts the focus back on Don't Allow. So does a Return or a Space within
  500 ms of the key that moved the focus: the focus rests a moment on a button before its key counts. A click counts 500 ms after the last key.
- **One request at a time**, and never over a popup the person has open, nor over anything of the shell that holds the keyboard: Search, Apps, the
  Overview, the Switcher, the Layout Editor, the choice of a part, the feed, the tools of a capture (`SessionState.attention`): the program is told to
  try later. An agent that gives up its call, or ends, takes its request away.
- **After a refusal the person is asked for no program**, whatever its name or its channel: 30 s, then twice as long after each other refusal, 8 min at
  most. The program that was refused is told `declined`; the others `paused`, which says that the person is not asked for now, not that they refused.
  The time is elapsed time: setting the clock changes nothing. The count ends when the person allows something, an hour after that time, or when the
  switch in Settings is turned off. Stop counts as a refusal. So does a request its program takes away, from the
  second in a row without an answer of the person: giving up just in time must not ask again and again. The programs the person agreed to are not held.
- **Never with a password.** While a sheet that asks for one is open, or its keys may still come (`SessionState.authorizing`, `securityKeyboard`), every
  call of the class "Ask first" answers `later`, with an agreement too. A request on the screen when it opens goes and answers `later`: it is not a
  refusal.
- **While an agreement lasts, In Progress shows it**: "An agent can change this desktop", who, and **Stop**. The entry is the shell's own
  (`MenuBridge.showOwn`), always among those the menu bar shows. Stop ends the agreement, not the channel: a later change asks again.
- **The agreement ends** with the channel: the program's end, the lock, the switch, the shell.
- No IPC function answers for the person, but `agent answer` in a dev session.

## 5. Settings
Settings › Privacy & Security › Agents (`apps/settings/qml/AgentsPage.qml`): the switch `agents.enabled`, what an agent can read, what is asked first,
where what it reads goes, and the line to paste for each agent, with Copy. **Grassfield writes nothing in an agent's own settings**, so turning agents off
leaves the line there: the page says so, with the command that takes it out. The two lines were checked with `claude mcp add` and `codex mcp add`
(Codex 0.180.0), the two others with the help of `claude mcp remove` and `codex mcp remove`.

**Tests:** `tests/unit/tst_agentlink.qml`, `tst_agenttools.qml`, `tst_ongoing.qml`; `tests/shell/agent_link.sh` (the real program, `qs ipc` and shell:
programs that do not behave, the two forms of the protocol, then the agreement); `tests/shell/agent_request` (the panel, with real keys and clicks,
and the agreement's times and sheets); `tests/unit/tst_settingsagents.qml`, `tst_settingsprivacy.qml`.
