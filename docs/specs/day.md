# Your Day

Cahier des charges R-6.19.10 to R-6.19.13 · ADR-0116 · Code: `shell/notifications/Day.qml` (the state, the words, the notices), `DayLogic.js` (pure), `FeedDay.qml` (the card),
`shell/search/Brief.qml` (the view of Search) · Related: `docs/specs/agenda.md`, `docs/specs/tasks.md`, `docs/specs/widgets.md` (weather), `docs/specs/notifications.md`

## What it says
Sentences made by rule (`Day.summary`), in this order:
- the agenda, with an account: the meeting that goes on and its end; the next event, and how many follow; what lasts all day; "Nothing more in the agenda today." when nothing is left, or "Some events could not be read." when the
  program left some out (`docs/specs/agenda.md` AG14): the day is then never said to be empty, nor is tomorrow;
- the tasks that press (`Tasks.pressing`: due, late, or marked to come first): how many, how many are late, and the first one's words when there is room for it;
- from 18:00 (`DayLogic.EVENING`): what was done today, and how tomorrow starts.

Beside them: the weather, only while a Weather widget is placed (the day never makes the computer ask for a place), and the documents opened last (`RecentItems`: none when Settings keeps none).

## Where
- **The Feed's card**, under the head: shown while `day.card` is on and there is an account, a task that presses, a Weather widget or, in the evening, something done. Its head folds it until midnight. Below the sentences: the
  weather, the next events (`day.events`, with Join), the first tasks (`day.tasks`, with their box) and the last documents (`day.recent`, a click opens them). "Open the Day" shows it whole (`TaskSheet`, the day). Tab goes from the head to the card, then to the
  timers.
- **Search**, "Your Day": the day in full, Copy, and, with a model on this computer, "Sum Up: On this computer, with …". The model's words come above the day and say who wrote them. The card has the same button once Search found a model.
- **The morning's notice** (`day.notice`, off; `day.at`, 08:00): once a day, the first time the session is open and unlocked after that hour, for four hours. A click opens the Feed.
- **The reminder of an event** (`day.meetings`: 0, 5, 10, 15 or 30 minutes; 10): once for each time an event starts, never for one that lasts all day. Join on the banner when its address is one the agenda knows. An event that moved is told again for its new hour.

Nothing is told while the session is locked; what is still due comes once it is unlocked. Calm holds both notices.

## What is kept
`$stateDir/day.json`, the person's alone: the day of the last notice, the day the card was folded, the numbers of the events told (an opaque number and an hour, at most 100, gone once they started) and whether a model was found. No title, no place.

## What it does not do
It writes nothing in a calendar, reads no mail and no document, sends nothing on the network, and starts no model by itself.

## Tests
`tests/unit/tst_day.qml` (the rules), `tests/shell/day_shown.sh` (the card, the notices and the view on the real services), `tests/unit/tst_notifcenter.qml` (Tab in the Feed).
