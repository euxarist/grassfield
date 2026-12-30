# José

José is the system's AI (Q-175): a name, not a character. This page is what the person sees of him and how the shell asks a model. The decisions are in ADR-0113, the rules in the
cahier des charges § 6.15, the order of work in `docs/release/jose-plan.md`. What he can do is in `docs/specs/say.md`, what a service gets in `docs/specs/ask-services.md`.

**Needs the dedicated security review (R12)** before it is merged: the path to a model, the earlier questions, the text that goes with one.

Files: `shell/jose/` (`Jose.qml` what he knows, `Jose.js` pure, `JosePanel.qml` what is drawn), `shell/search/` (`Models.qml` and `Models.js` where a text may go, `Asking.qml` one question
at a time, `StepWords.qml` the words of an action), `shell/menubar/MenuBar.qml` (`joseButton`), `shell/overlay/Overlay.qml` (`josePanel`).

## 1. His name in the menu bar
- The word **José**, a status item, on by default (`menubar.showJose`; Settings > Menu Bar). A click opens the panel under it, another one folds it. Without the item the key still works (section 6), and
  the panel opens at the same place.
- While an answer is awaited the horizon line moves under the name, and its accessible name says "José, waiting for an answer". Once an answer came with the panel folded, the bar reads
  "José: answer ready" until the panel is opened. No banner, no sound, nothing that blinks. Under Reduce Motion the line stands still (`HorizonProgress`).
- When the bar is short of room, "answer ready" is the first thing to go; the name and its line stay.
- At rest nothing runs: no timer, no request. The models are looked for when the panel opens.

## 2. The panel
A popup of the menu bar (`Popups`, kind `jose`), so there is one at a time, a click outside folds it, and it is never over the lock. `jose.panelWidth` wide, as tall as what it holds up to
`jose.panelMaxHeight` and to the room of the display; past that the conversation scrolls and the last question comes to the top. Highland Mist, the form of every popover of the bar
(`docs/design-system.md` 12.5). From the top:
- **Who answers**, when there is a choice: the model of this computer, then Claude and Codex when they are turned on and signed in (`Models.destinations`). The choice is the person's, for the session.
  It never changes by itself: when the chosen one is gone, the panel says who answers now, and a Return pressed as the place changes sends nothing (`panel.alertArmMs`).
- **New Conversation** and **Fold into the Menu Bar**.
- **The conversation**: each question, the text that went with it by name and number of words, the answer or the list of actions, and under it where it went and "A model can be wrong.".
- **How the last question goes on**, with its buttons, always in view: Stop; then Copy, Paste (into the window the panel opened over, ADR-0034), Try Again; Send; Run, Undo All, Keep….
- **The field**, and under it where the question goes, "On this computer, with llama3.2:3b" or "Sent to Anthropic, with Claude", and how many earlier questions go along.

| Case | What happens |
|---|---|
| No model, no service | A sentence says what is missing, with Open Settings…. The field cannot be typed in. |
| Return in the field | The question goes, or the actions are asked (section 4). The Return a dictation tool types at the end of its text is not the person's (`Dictation.qml`). |
| Return in the empty field | The first button, except while an answer is awaited. |
| Esc | Stops the answer that is being written; else folds the panel. |
| Another menu opens, or a click outside | The panel folds and the answer goes on. |
| A notification comes | Its banner stands under the panel (`Popups.panelFoot`, `jose.bannerGap`), never over it. |
| Hidden bar, full screen | The panel opens at the same place and the bar does not come with it. |
| Several displays | The panel is on the display in use; the name and its state are in every bar. |
| The screen locks | The panel folds and the answer that is being written stops ("Stopped when the screen was locked"). What was answered stays, behind the lock. |

**Keyboard and screen reader.** Tab goes through every control; the wait, the answer and the failure are announced once each; a failure is an alert, in words.

## 3. Where a text may go
`Models.js` is the one table, `Models.qml` the one place that reads it, for Search, José and the apps.

| Kind | This computer | Claude, Codex | Shown whole first |
|---|---|---|---|
| `typed` | yes | when turned on | when the place that sends it does not show it whole |
| `given`: selected, or read in a file the person named | yes | when turned on | always, for a service (Q-179) |
| `picture`, `menus`, `measures` | yes | never | as `typed` |
| `own`: messages, notifications, memos | only when Ollama itself listens | never (Q-180) | — |

- **Ollama itself**: when another program holds its port (`LocalModel.by`: ssh, a container), the place reads "Through ssh, with …", what the row does not show whole is shown first, and what is the person's own goes
  nowhere.
- **A kind nobody named goes nowhere.** A new use of a model starts by a line in this table.
- **A service turned off** in Settings > Search is gone from the panel, from Search and from every list at once; the rest does not depend on it (Q-174).
- The way is read again right before the text leaves. When it is not the one that was said, nothing is sent, and the panel says where it would go now.
- No API key is kept by Grassfield (Q-182).

## 4. A question, or something to do
- One field. A sentence that asks for actions (`Say.asked`), with a model that passed the measure of `docs/specs/say.md`, shows **Show Actions** first, then **Ask**. Any other shows Ask alone. José never
  chooses in silence.
- The list is shown, with "Nothing has changed yet.", then Run, Undo All and Keep…, as `docs/specs/say.md` section 4 says. Run answers once the list has been there for `panel.alertArmMs`.
- What he cannot do is said, with Ask, which puts the same sentence as a question.
- A list of actions is no part of the conversation: a sentence that asks for actions is read alone, as it was measured, and nothing of the list goes with a later question.

**From Search.** Its rows "Ask José" and "Tell José" are the same as before (`docs/specs/command-palette.md` section 3.8). Choosing one opens the panel with the sentence. It is asked at once when the row showed all of it and
where it goes; otherwise it waits in the field, for a Return.

## 5. A question that follows another (ADR-0113 D-3)
- The conversation is **in memory only**. New Conversation erases it, and so does the end of the session. Nothing is on the disk and no word of it is in the journal.
- The earlier questions and their answers go with the new one, and the panel says so under the field. **Only those that went to the same destination go**: a conversation held on this computer does not leave it
  because the next question is for Claude.
- At most 6 of them and 24,000 characters, the oldest left out first, never half of one. Only whole answers. The panel shows the last 20.
- The model of this computer gets them as a conversation (`POST /api/chat`), with the fixed instruction to answer briefly (Q-181). A service gets them in the one text of its question, each under a line that says whose it is
  (`Jose.asText`): `grassfield-ask` keeps its rules, one process and one question.
- When the whole needs more room than Ollama gives by itself, the room is asked for (8,192 to 32,768 tokens).

## 6. Tests
- `tests/unit/tst_jose.qml` (what goes with a question), `tests/unit/tst_models.qml` (the table, every pair of kind and destination).
- `tests/shell/search_ask.sh`, `search_ask_service.sh`, `search_say.sh`, `search_say_menu.sh`: the real Search, José and curl against stand-ins: the way from a row to the panel, whole request bodies, the follow-up, the lock,
  the port held by another program, Run, Undo All, Keep.
- `tests/shell/jose_panel`: the panel in every state, at 1366 × 768; `JOSE_SHOTS=DIR` writes a picture of each.
- `tests/shell/panel_exit_wiring.sh`, `tests/unit/tst_overlayblur.qml`, `tst_popupkinds.qml`: the popup's own rules.

**Not verified:** the panel over a real Hyprland session (blur, several displays, a hidden bar), the time it takes to open (95 % within 300 ms, Q-166), and a screen reader.
