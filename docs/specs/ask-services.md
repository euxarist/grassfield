# A question to a service on the internet

ADR-0094 D-2, D-3 and D-8 (slices 8.1 and 8.2). Search sends a question that was typed to a service the person chose, through the agent they
already have and are signed in to, and shows the answer in the detail view (`docs/specs/command-palette.md` sections 3.7 and 3.8). Nothing else
of Grassfield is sent by this path. **Dedicated review R12 required**; the row does not ship before the legal answer
(`docs/legal/d1c-review-packet.md`, D-8).

Files: `packaging/bin/grassfield-ask` (runs the agent), `shell/search/AskService.js` (what it says, read), `AskService.qml` (the helper's
processes), `Search.qml` (`mkAsk`, `askModel`, `serviceEndText`), `apps/settings/qml/SearchPage.qml`.

## 1. What the person sees
- **Off until they turn it on** in Settings › Search, service by service. Off, the agent is never run; Settings only looks whether its file is
  there, to offer the switch.
- **A row of its own** in the group "Ask", under the one of the model of this computer: the text that will be sent, word for word, and "Sent to
  Anthropic, with Claude". It is there when the agent is signed in and can be limited to a question. As the other Ask rows, it is never chosen for
  the person: Return right after typing sends nothing.
- **Only what was typed in the field.** The text commands, a file, a text or a picture of the screen, the diagnosis, Say and the menus go to a model
  of this computer or nowhere. No row for them names a service.
- **The answer** comes as it is written, with Stop, then Copy, Paste and Try Again, as in section 3.8. Try Again goes to the same service.
- **A refusal is said, and nothing goes elsewhere**: signed out, set up for another server, a version that cannot be limited, the account refused,
  its limit reached, no network, three minutes passed. The service's own words are not shown.
- **Settings** says who receives the question, what the agent adds by itself, and which account it is signed in with, in the agent's words. The page
  no longer says that what is typed never leaves the computer: it stays there unless the person sends it to a service they turned on.

## 2. What is sent
| | |
|---|---|
| By Grassfield | the text of the row, and one fixed instruction (`INSTRUCTIONS`: answer briefly, in the question's language, in plain text) |
| By Claude Code, by itself | the date, the platform and version of the system, the name of the shell, the path of its working folder (always `/question`), the name of the model, a random identifier of this installation and of the question |

Measured with Claude Code 2.1.358 (`tests/shell/ask_agent_real.sh`): one request of 2.3 KB for a question of 20 characters, no tool in it.

## 3. `grassfield-ask`
A program that runs for one question. `--find claude` says whether the agent is installed, without running it; `--status claude` asks the agent
how it is; `claude` reads a question on its standard input and prints events, one JSON object a line. The states and the ends are in its header.

- **Which program:** `claude` in one of a few fixed places (a package's, its installer's, npm's), never by PATH, and only a file that nobody but
  root or the person can write. It is run as it is. A shim of a version manager (mise, asdf) is not one: it does not work without the person's settings.
- **How it is run:** a transient user unit (`systemd-run --user`), at most 180 s, 1 GB and 64 tasks (it took 124 MB and 11).
- **In a box where the person's files are not** (bubblewrap, which `grassfield-desktop` depends on already; `box` in the program). It holds `/usr`, `/etc`
  and `/opt`, read-only; the agent's own program, read-only; an empty working folder; the network. Of the person it holds the folder of the agent's
  account alone, in which every file and folder but the account is hidden: the instructions, the settings, the skills, the past conversations. So a file is
  out of reach whatever the agent, or a new version of it, does with a text. The agent's status is asked in the same box.
- **The account's folder is the real one and can be written**, because the agent renews its sign-in there by replacing a file, under a lock that the person's
  other agents share. With the file shown alone, Codex asked for a renewal 23 times and could not keep one, which can sign the person out.
- **The environment is chosen, not inherited:** a home folder that does not hold the person's name, a fixed PATH, the language. `CLAUDE_CONFIG_DIR` says
  which folder of the account is shown. `ANTHROPIC_API_KEY`, `ANTHROPIC_BASE_URL` and the like do not pass: they would change who pays or who receives.
- **The options:** `-p --restricted --tools "" --strict-mcp-config --no-session-persistence --disable-slash-commands`. No tool, no server, no hook, no
  settings nor instructions of the person or of a project, nothing kept.
- **A text is never a command of the agent.** Without `--disable-slash-commands`, a question that starts with "/" runs one: `/heapdump` wrote the
  agent's memory in the home folder, `/init` sent a long instruction. The option is there, and the text goes after a line break, which is enough by
  itself. "@name" makes the agent send the file of that name from its working folder: that folder is empty.
- **Checked before each question:** the agent's help must name every option; its status must say that it is signed in, and to its own service. Without bubblewrap, or where no box can be made, the agent is not run at all.
  An organization's settings (`/etc/claude-code`) that name another server count as another service. If one check fails, nothing is sent and no less restricted
  form is tried; the row goes away and a line of the journal says which state it was.
- **Checked again when it starts:** the agent lists its tools and servers in its first event. If it lists one, or does not list them, it is stopped,
  and no question goes to it until the shell starts again.
- **The question is on standard input**, never in an argument, and in no journal.
- **It ends** with Stop, a new query, its view closed, Search closed and the lock, or when the shell is gone: the helper kills the whole unit.
- **It asks a service that refuses three times**, not eleven as the agent does by itself (more than a minute).

## 4. Settings and the shell
`search.askServices.claude` (false). Settings asks the running shell, `search askServices`, which answers `[{id, on, state, account}]` and sends no
question. "ready" is used again for an hour, any other state for a minute; both are asked again after a question that ended on them.

A development session asks no service: `AskService.qml` runs only the helper that `GRASSFIELD_ASK_AGENT` names, which tests set.

## 5. Tests
- `tests/shell/ask_agent.sh`: the helper against stand-ins of the agent, bubblewrap, `systemd-run` and `systemctl`: what it gets, where, who is not
  asked, every end.
- `tests/shell/ask_agent_box.sh`: the real box, with a program in the agent's place that looks for the person's files, writes where it can and
  renews its account. Skipped where no box can be made.
- `tests/shell/ask_agent_real.sh`: the person's real Claude Code against a stand-in for its service, **in a network without a way out** and
  with a dummy key: what is really sent; nothing of the person's; eight texts that look like commands or files. **To run at each new
  version of the agent**, which can change its options. Skipped without the agent or
  bubblewrap.
- `tests/shell/search_ask_service.sh`: the real Search and helper with the stand-in agent, from the switch to the answer.
- `tests/unit/tst_searchaskservice.qml`, `tests/unit/tst_settingssearch.qml`.

**Not verified:** a real answer from the service (no test may ask it), and the unit under a real user manager, whose stand-in runs the same
command without its limits. Both are on the list for the owner's machine.

## 6. What this does not protect against
- **What the service does with the question.** It is the person's account and its terms.
- **An agent changed by its maker.** A new version could add to what it sends. The checks see its options and its tools, not its words to its service;
  `ask_agent_real.sh` does, when it is run.
- **The system's own folders** are readable in the box: what a person put in `/etc`, `/opt` or `/usr` is there.
- **A program that runs as the person** can replace the agent in the home folder, as it can read the agent's account there.
