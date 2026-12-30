# Tasks spec: what is to do

Cahier des charges R-6.19.6, owner decision Q-174. The tasks are the person's own list, on this computer only. The agenda's events are another thing, read from
elsewhere (`docs/specs/agenda.md`).

## 1. A task
`shell/services/TasksLogic.js` (pure), `shell/services/Tasks.qml` (the state).

| Field | What it is |
|---|---|
| `text` | one line of plain text, at most 200 characters |
| `day` | none, or a day of the calendar |
| `first` | whether it comes before the others |
| `done` | when it was done, or 0 |

- T1. **The order**: what is due today or before; what comes first; what has no day; the coming days, the nearest first. In each, what comes first is above.
- T2. **What is late says so** in a word ("Late, Yesterday"), never by a colour alone.
- T3. **A done task stays to the end of its day**, struck through, to be undone; then it goes. No history of what was done is kept.
- T4. At most 200 tasks to do. A full list refuses a new one and says so.

## 2. Adding one
- T5. The words may end, or begin, with a day in English or French, whatever the session's language: today, tomorrow, the day after, a weekday (its next one; today's own name
  is in a week), after "for", "on", "by", "pour", "avant", "le". The day leaves the words. A "!" at either end puts the task first.
- T6. From Search: "task call Ewa tomorrow", "tâche : acheter du pain demain" (also "to-do", "à faire", "add a task", "ajouter une tâche"): a row, and Return adds it. It never
  adds without that row being chosen.
- T7. From the Tasks widget (+), the list it opens, and a day of the Calendar widget (`docs/specs/widgets.md`).

## 3. Where they are
- T8. `$stateDir/tasks.json` (0600, version 1), written whole by the shell's own process: what a task says is on no command line. A file that does not read is copied to
  `tasks.json.bak` before the next write. A task that does not read is left out, the others stay.
- T9. They are sent nowhere (`PRIVACY.md`).

## Tests
`tests/unit/tst_tasks.qml` (what is typed, the order, the changes, the file), `tests/unit/tst_widgets.qml` (the widget's manifest).

## Limits
- No repeated task and no hour: a reminder has an hour (`docs/specs/notifications.md`, "Timers and reminders").
- The tasks of a calendar account are not read.
