# ADR-0116: The day in short

Status: Accepted (asked by the owner, Q-174) · Date: 2026-12-30 · Decider: owner (the need); the lead, by delegation, for the way ·
Amends: ADR-0067 D-4 and ADR-0094 (what may go to the model of this computer) · Related: ADR-0113 (agenda), ADR-0045 OC-14 (weather)

## Context

The owner asked for "a smart daily briefing: the agenda of the day, the weather, the tasks that matter, the meetings to come, the recent activity, a summary of the day", fed by a
model. ADR-0067 D-4 lets only a text the person typed, or shows, go to a model, and names no agenda. A summary that needs a model would leave most people without one.

## Decision

1. **Rules write the briefing**: the sentences come from the agenda, the tasks, the hour and the weather, on this computer, with no model. It is right or it is a fault to correct, and it works for everyone.
2. **It asks for nothing.** It shows what the person already gave: the calendars they added, their tasks, the weather if its widget is placed, the recent documents if they are kept. With none of these the card is not there.
3. **Three places**: a card at the top of the Feed, foldable for the day, which one can act on (tick a task, join a meeting, open a document); a view in Search ("Your Day"); a notice in the morning, off until the person wants it.
4. **A reminder before an event**, ten minutes unless they choose otherwise, with Join when it is a meeting. Calm holds it as any other banner: Calm means calm.
5. **A model may put it in words, when the person asks.** In the view of Search, which shows the whole text, "Sum Up" gives that text to the model of this computer, through the path of ADR-0094 (its place is named on the button, a
   moved model gets nothing). This is what D-4 gains: *the text of the day, as shown on the same view, at the press of its button*. Never by itself, never to a service on the Internet. The text holds other people's words (the title of an invitation): it goes
   between marks, and what comes back is only shown, never run.
6. **The name** is "Your Day" (fr « Le point du jour »): not a name that claims an intelligence, and none of Apple's.

Ways not taken:

| Way | Why not |
|---|---|
| A summary written by a model each morning | It reads the agenda without being asked, wakes the processor for a text nobody may read, and can be wrong about an hour |
| A window at login | It stands between the person and their work |
| Reading the mail for tasks | It is another permission, for a guess |

## Consequences

- `shell/notifications/Day.qml` and `DayLogic.js`; `FeedDay.qml`; `shell/search/Brief.qml`; the section `day` of the settings; `$stateDir/day.json`, which says whether today was told and not what it holds.
- `docs/specs/day.md`, the cahier (R-6.19.10 to R-6.19.13) and the privacy notice say it.
