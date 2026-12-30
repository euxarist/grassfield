# Agenda spec: the events of the person's calendars

Owner decision Q-174 (cahier des charges § 6.19); decision record: `docs/decisions/ADR-0113-agenda.md`. In the interface: "Agenda" in both languages. Code: `apps/agenda/`
(`grassfield-agenda`), Settings (`AgendaPage.qml`, `AddAgendaAccountSheet.qml`, `RemoveAgendaAccountSheet.qml`, `Agenda.js`, `AgendaWords.qml`).

**R12:** the requests, the Vault and the reading of what servers send need the dedicated security review before release.

## The program

`grassfield-agenda VERB` answers one JSON object on its standard output and ends: 0; 1 when it says `"ok": false`; 2 for a wrong question, with nothing on the standard output.
What must not be seen in a list of processes comes on its standard input. On the standard error it says only what a wrong question was, and the number of an error of the Vault.

| Verb | For | Does |
|---|---|---|
| `accounts` | Settings, the shell | `{accounts: […]}`: what is kept, without the network or the Vault |
| `add` (stdin) | Settings | `{kind: caldav \| address \| file, address, user, password, name}`: tries the account, then keeps it: `{ok: true, account}` or `{ok: false, why}`. With `{id, password}` or `{id, address}`: the same for an account that is there |
| `remove ID` | Settings | `{ok, changed, left, accounts}`; `left`: the Vault, which stayed closed, still holds its secret |
| `show ACCOUNT CALENDAR on\|off` | Settings | `{ok, changed, accounts}`. A calendar that is hidden is not kept: one shown again needs a `refresh` |
| `refresh [--asked] [ID]` | the shell; Settings with `--asked` | reads the accounts one after the other: `{changed, accounts}`; `changed`: the events are not the same. `ok: false`, `why: disk` beside them when what was read could not be saved. `--asked`: a person asks, so the Vault may ask to be unlocked and a refused account is tried again |
| `events --from YYYY-MM-DD --days N` | the shell | `{events: […], read, partial}`, from what is kept only; N from 1 to 62; `read`: the oldest of the last good readings of the accounts shown, 0 for none; `partial`: the ids of the accounts some of whose events may be missing (AG14), `[]` when nothing is |

It runs itself once for each account, with two verbs that nobody else uses: `refresh-one ID [--asked]` (`{changed, kept}`) and `events-one ID --from … --days …` (`{events, partial}`, `partial` true or false).

- An account: `id`, `kind`, `name`, `host`, `user`, `state`, `read` (ms, the last reading that went well), `calendars: [{id, name, shown}]`.
- `state`: `ok`; `refused` (the password, or an address that was withdrawn); `unreachable` (no answer, not a calendar, a file that is gone); `unreadable` (too large, or its reader stopped
  before the end: AG14); `locked` (the Vault is); `never`.
- `why`: `address`, `refused`, `unreachable`, `unreadable`, `certificate`, `nothing` (no calendar there), `full` (20 accounts), `vault`, `plain` (`http`), `known` (it is there already), `disk`.
- An event: `id` (the same at each reading), `title`, `place`, `start`, `end` (ms), `allDay`, `firstDay`, `lastDay` (both included, in the computer's zone), `calendar` (its name), `link`,
  `answer` (`accepted`, `declined`, `tentative`, `none`: the person's own), `cancelled`. Sorted by their start, those of a whole day first.

## Rules
- AG1. **Read only**: the program sends `GET`, `PROPFIND` and `REPORT`, and nothing else.
- AG2. **Off costs nothing.** No account at first; without one, nobody runs the program but Settings' page, and no server is asked.
- AG3. **The password's way.** `https` only (`http` on 127.0.0.1 in a development process, for the tests), with the system's certificates. The password goes to the server the person typed: same
  scheme, name and port; iCloud's numbered servers are the one exception (`web.cpp` `mayCarry`). Redirections are followed by the program, five at most, never by Qt. No cookie, no cache.
  A calendar's address carries no password, and its server may send to another one: of the internet only, on port 443, at an address that is checked and then used. Not one of those that every
  network has for itself (`isPublic`), nor one of the networks this computer is on, by its interfaces (`isNear`: with IPv6 their addresses are of the internet too). A proxy looks the names up itself:
  behind one, the port, `localhost` and an address that is written are checked, not where a name leads. The server the person typed may be on their own network.
- AG4. **The Vault** (schema `org.grassfield.Agenda`, one item for each account): the password, or the whole address of a calendar. Neither is in a file, an argument, the environment, an answer
  or a journal. The program leaves no core file, and the session's other programs cannot read its memory.
- AG5. **A refresh nobody asked for** neither has the Vault ask nor tries an account that was refused or unreadable again within six hours. A reading counts only if no other was saved since it
  began, or if it went well where that one failed: the answer to an old password does not take the place of the new one's.
- AG6. **What fails loses nothing**: the last events stay, with the time of their reading.
- AG7. **Nothing is read twice.** CalDAV: the calendars' marks in one question; for a calendar that changed, or on a new day, the marks of its events; then only the events that are new or
  changed. An address: `If-None-Match`.
- AG8. **What is kept** of an event: title, place, times, repetitions and their exceptions, status, the person's own answer, the meeting's address. From 7 days ago to 60 days ahead, for calendars that
  are shown (`$XDG_STATE_HOME/grassfield/agenda`, 0700, files 0600; ADR-0020).
- AG9. **The person's own answer** is found by their addresses: the ones the CalDAV server gives, the user name when it is one, the address inside Google's secret address, or the calendar's name when
  it is one.
- AG10. **Times.** A `TZID` is the computer's own zone of that name, whatever the text says of it: an IANA name with a `/`, the same behind a prefix (`/mozilla.org/20050126_1/Europe/Paris`), `UTC`,
  `GMT`, or Windows' name of it. An IANA name of one word (`EST`, `CET`, `Israel`) may be a program's own: it is the zone the text describes, and the computer's only
  when the text says nothing of it. Any other is the zone the text describes. A time without a zone is on the computer's clock, as RFC 5545 has it. A repetition keeps its hour through a change of hour; an hour that does not exist that day moves by the change.
  An event that comes back each year and begins before 1900, such as a birthday written in 1604 because nobody said its year, is worked out from a year since then in which its day is the same day of the
  week. Without a repetition, an event that old is over.
- AG11. **Meetings**: `link` is found in `CONFERENCE`, `X-GOOGLE-CONFERENCE`, `URL`, `LOCATION`, then `DESCRIPTION`, among the first 20 addresses of an event, and only for these services: Google Meet, Zoom, Teams, Webex, FaceTime, Jitsi (meet.jit.si, 8x8.vc),
  Whereby, GoTo, Chime, Proton Meet, visio.numerique.gouv.fr, Framatalk. The whole path has the shape of a meeting of that service (`ical.cpp`), once every `%` is resolved, and no `..`. What follows a `#` is kept for FaceTime and
  Proton Meet only. Any other address is not given.
- AG12. **Bounds.** 20 accounts of 50 calendars; an answer of a server 8 MiB, an address or a file 32 MiB; 20 s for a request, 60 s for an account; 5,000 objects in an answer, 20,000 events in a text,
  64 KiB for a line, 256 KiB for an event, 16 MiB kept of an account; 254 characters for a person's address there, 4,096 for a calendar's; 62 days, 2,000 events in an answer. XML without entities. A
  process: 10 s of processor, 512 MiB of memory. The events of an account: 2 s of processor. A time zone that a text describes: a name of 200 bytes, 16 KiB, 50 parts, 2,000 changes of hour, rules that come once a year on a day
  that exists, at one time; 100 of them. A rule names 288 times a day at most.
- AG13. **A damaged `accounts.json`** is no accounts; the next change puts it aside (`accounts-damaged-….json`), and never writes over it.

- AG14. **One account never costs another.** Each is read, and its events worked out, by a process of its own (`child.cpp`), which ends with the one that waits for it. One that ends too soon leaves
  its account `unreadable`, with its last events, and the next is read. Nor does one event cost another of its account: the quick ones are worked out first. Each has a small part of a quarter of the
  time that is left, and again for those it was not enough for, as long as it serves some; the others then have 50 ms at least, one after the other. When there are more than 2,000 occurrences, an
  event that has few keeps them all and the others share the rest; the same between accounts. An object of a CalDAV calendar counts as one event, whatever it holds. What all the events of a calendar
  repeat is worked out once: the time zones that the text describes, by what they say and not by their name, from 1970 to the year after the days asked for. A rule by the day or by the week starts
  near those days, not when the event began. A calendar of 3,000 events takes 0.2 s of processor. Whatever is left out, by any bound, is said in `partial`. The shell then says "Some events could not
  be read." in the day of the Calendar widget and in Your Day, for the whole month asked for, and never that a day is empty.
- AG15. **An hour is never guessed.** A zone that the computer does not know, and that the text does not describe, describes in two ways, or not as a zone (a part without its `DTSTART`, `TZOFFSETFROM` or
  `TZOFFSETTO`, a rule with several hours or months, a line that is not understood, a repetition outside its parts, no end, a bound of AG12), gives no hour. Nor does a `TZID` that is empty. An event that begins or
  ends there is left out, with its repetitions, and `partial` says so when it may be of the days asked for. One time of an event costs that time only: a changed one (`RECURRENCE-ID`) whose own hour is not known is left out, and the one it takes the place of is
  not shown; when the time that is replaced or taken away (`EXDATE`) is on such a clock, the times of the event that it may be are left out, 14 hours before and 12 after, and a changed one whose own hour is
  known is shown; an added one (`RDATE`) is left out. A whole day needs no zone.
  "This event and the next ones", in the old way of RFC 5545 (`RANGE=THISANDFUTURE`): the changed one is shown, and the next ones are left out, since they are no longer at their old hour. `partial` says so.
- AG16. **What is damaged costs only itself**, and `partial` says so. An event or a zone that has lost its end, or a part of it, ends where the next one begins: the event is left out, and the zone
  gives no hour. An event whose beginning or end cannot be read is left out too. When its day is known, `partial` says so for the days near it only, and no longer once it is over. When it is a changed time, the one that it takes the place of is not shown either. When nobody can read which time of
  an event is replaced, it may be any of them: none is shown, except the changed one. When nobody can read which one is taken away (`EXDATE`) or added (`RDATE`), the event is shown with its other times:
  a date that comes back is better than an event that is missing. An empty `EXDATE`, `RDATE`, `DTEND`, `DURATION` or `RECURRENCE-ID`, which some programs write, is as if it was not there; when two
  events have the same name and one of them has such a `RECURRENCE-ID`, the last revision counts, as for any two, and `partial` says so. A changed time is one time: a repetition of its own is not worked
  out, which `partial` says. When a repetition is not understood (or its last day does not exist, it is longer than 2,048 bytes, or
  four others come before it), the first time is shown and the next ones are not.

## Settings › Agenda
- A page of the third group of the sidebar, with its own symbol (`calendar`). Nothing set up: what it is for, and Add an Account….
- One group for each account: whose it is and where, how the last reading went and when, its calendars with a check, Remove… (which asks), and Enter the Password… or Enter the Address… once it is
  refused. Then Refresh and Add an Account….
- Add an Account…: Google, iCloud, Nextcloud, Outlook, Another Server, Calendar Address or File, with a line that says what to type and where to find it. The account is tried before it is kept. The
  password and the secret address are hidden as they are typed, and leave the fields when the request goes, on Cancel and when the window closes.
- Settings runs `accounts`, `add`, `remove`, `show` and `refresh --asked` only (`systemguard.h` `isAgendaCall`). A dev session reads `accounts` (`GRASSFIELD_AGENDA_FIXTURE`: a canned answer) and changes nothing.
- The page follows `accounts.json`: a refresh of the shell shows at once.

## Tests
- `tests/unit/agenda/` (C++, also with ASan and UBSan): the calendars of Google, Outlook, iCloud and Nextcloud as they write them, hostile ones, the changes of hour in Paris and New York, exceptions, zones that are described, damaged or missing, wherever the computer is, events that are damaged,
  rules without end; many events, on a processor whose work is counted rather than timed; rules near the days asked for against the same ones from their beginning; the XML; where a password may go;
  where an address may lead, over TLS to a server of the test (`tst_web.cpp`); the meetings' addresses.
- `tests/integration/agenda.sh`: the program against a small server on the loopback (`tests/fixtures/calendar-server.py`) and a Vault in a file (`GRASSFIELD_AGENDA_VAULT`, development processes only);
  calendars that cost too much beside a healthy one, a calendar of many events, readers that are stopped, a password that changes while the old one is tried.
- `tests/unit/tst_settingsagenda.qml`, `tests/unit/settings/` (what Settings may run, the password by the standard input).

The Vault itself was tried by hand on 2026-12-30, with libsecret 0.21 and gnome-keyring 51 on a bus of their own: an account added, read, removed; and, once the Vault was locked, a
refresh that says "locked" and has nothing asked.

**Not verified:** a real account of any service; an address that leads to a server with IPv6 (that test skips itself where there is none).
