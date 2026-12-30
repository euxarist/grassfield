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
| `refresh [--asked] [ID]` | the shell; Settings with `--asked` | reads the accounts one after the other: `{changed, accounts}`; `changed`: the events are not the same. `--asked`: a person asks, so the Vault may ask to be unlocked and a refused account is tried again |
| `events --from YYYY-MM-DD --days N` | the shell | `{events: […], read}`, from what is kept only; N from 1 to 62; `read`: the oldest of the last good readings of the accounts shown, 0 for none |

- An account: `id`, `kind`, `name`, `host`, `user`, `state`, `read` (ms, the last reading that went well), `calendars: [{id, name, shown}]`.
- `state`: `ok`; `refused` (the password, or an address that was withdrawn); `unreachable` (no answer, not a calendar, a file that is gone); `locked` (the Vault is); `never`.
- `why`: `address`, `refused`, `unreachable`, `certificate`, `nothing` (no calendar there), `full` (20 accounts), `vault`, `plain` (`http`), `known` (it is there already), `disk`.
- An event: `id` (the same at each reading), `title`, `place`, `start`, `end` (ms), `allDay`, `firstDay`, `lastDay` (both included, in the computer's zone), `calendar` (its name), `link`,
  `answer` (`accepted`, `declined`, `tentative`, `none`: the person's own), `cancelled`. Sorted by their start, those of a whole day first.

## Rules
- AG1. **Read only**: the program sends `GET`, `PROPFIND` and `REPORT`, and nothing else.
- AG2. **Off costs nothing.** No account at first; without one, nobody runs the program but Settings' page, and no server is asked.
- AG3. **The password's way.** `https` only (`http` on 127.0.0.1 in a development process, for the tests), with the system's certificates. The password goes to the server the person typed: same
  scheme, name and port; iCloud's numbered servers are the one exception (`web.cpp` `mayCarry`). Redirections are followed by the program, five at most, never by Qt. No cookie, no cache.
- AG4. **The Vault** (schema `org.grassfield.Agenda`, one item for each account): the password, or the whole address of a calendar. Neither is in a file, an argument, the environment, an answer
  or a journal. The program leaves no core file, and the session's other programs cannot read its memory.
- AG5. **A refresh nobody asked for** neither has the Vault ask nor tries a refused password again within six hours.
- AG6. **What fails loses nothing**: the last events stay, with the time of their reading.
- AG7. **Nothing is read twice.** CalDAV: the calendars' marks in one question; for a calendar that changed, or on a new day, the marks of its events; then only the events that are new or
  changed. An address: `If-None-Match`.
- AG8. **What is kept** of an event: title, place, times, repetitions and their exceptions, status, the person's own answer, the meeting's address. From 7 days ago to 60 days ahead, for calendars that
  are shown (`$XDG_STATE_HOME/grassfield/agenda`, 0700, files 0600; ADR-0020).
- AG9. **The person's own answer** is found by their addresses: the ones the CalDAV server gives, the user name when it is one, the address inside Google's secret address, or the calendar's name when
  it is one.
- AG10. **Times.** A `TZID` is the computer's own zone of that name (Windows' names too), else the one the text describes. A time without a zone is the computer's. A repetition keeps its hour
  through a change of hour; an hour that does not exist that day moves by the change.
- AG11. **Meetings**: `link` is found in `CONFERENCE`, `X-GOOGLE-CONFERENCE`, `URL`, `LOCATION`, then `DESCRIPTION`, and only for these services: Google Meet, Zoom, Teams, Webex, FaceTime, Jitsi (meet.jit.si, 8x8.vc),
  Whereby, GoTo, Chime, Proton Meet, visio.numerique.gouv.fr, Framatalk. Any other address is not given.
- AG12. **Bounds.** 20 accounts of 50 calendars; an answer of a server 8 MiB, an address or a file 32 MiB; 20 s for a request, 60 s for an account; 5,000 objects in an answer, 20,000 events in a text,
  64 KiB for a line; 62 days, 5,000 events in an answer and 2,000 of one repetition; 4 s for the repetitions of an answer, 60 s of processor for a run. XML without entities.
- AG13. **A damaged `accounts.json`** is no accounts; the next change puts it aside (`accounts-damaged-….json`), and never writes over it.

## Settings › Agenda
- A page of the third group of the sidebar, with its own symbol (`calendar`). Nothing set up: what it is for, and Add an Account….
- One group for each account: whose it is and where, how the last reading went and when, its calendars with a check, Remove… (which asks), and Enter the Password… or Enter the Address… once it is
  refused. Then Refresh and Add an Account….
- Add an Account…: Google, iCloud, Nextcloud, Outlook, Another Server, Calendar Address or File, with a line that says what to type and where to find it. The account is tried before it is kept. The
  password and the secret address are hidden as they are typed, and leave the fields when the request goes, on Cancel and when the window closes.
- Settings runs `accounts`, `add`, `remove`, `show` and `refresh --asked` only (`systemguard.h` `isAgendaCall`). A dev session reads `accounts` (`GRASSFIELD_AGENDA_FIXTURE`: a canned answer) and changes nothing.
- The page follows `accounts.json`: a refresh of the shell shows at once.

## Tests
- `tests/unit/agenda/` (C++, also with ASan and UBSan): the calendars of Google, Outlook, iCloud and Nextcloud as they write them, hostile ones, the changes of hour in Paris and New York, exceptions, rules without
  end; the XML; where a password may go; the meetings' addresses.
- `tests/integration/agenda.sh`: the program against a small server on the loopback (`tests/fixtures/calendar-server.py`) and a Vault in a file (`GRASSFIELD_AGENDA_VAULT`, development processes only).
- `tests/unit/tst_settingsagenda.qml`, `tests/unit/settings/` (what Settings may run, the password by the standard input).

The Vault itself was tried by hand on 2026-12-30, with libsecret 0.21 and gnome-keyring 51 on a bus of their own: an account added, read, removed; and, once the Vault was locked, a
refresh that says "locked" and has nothing asked.

**Not verified:** a real account of any service.
