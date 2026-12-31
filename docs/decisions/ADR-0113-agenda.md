# ADR-0113: Agenda, the events of the person's calendars, read only

Status: Accepted · Date: 2026-12-30 · Decider: owner, the feature and its moment (cahier des charges, section 13, Q-174); the rest by delegation, each choice below ·
Related: cahier des charges § 6.19; ADR-0104 (a program run by Settings, the Vault), ADR-0020 (files), ADR-0019 (run mode), R12 · Amends: the settings
spec's exclusion of internet accounts, for calendars only · Behaviour: `docs/specs/agenda.md`

**Security-sensitive (R12).** The program holds passwords, speaks to servers and reads texts that others write. It needs the dedicated security review
before it is released.

## Context

The owner wants the events of the day in a briefing and on the desktop's widgets (Q-174). Nothing on the system reads a calendar: there is no Evolution Data
Server, no Akonadi, no reader of `.ics` files. People have their calendars at Google, iCloud, Nextcloud, Outlook, Fastmail or in a file.

### What was looked at (2026-12-30)

- **Evolution Data Server and GNOME Online Accounts** do all of it, and more: two sets of services that stay in memory, their own settings, and for Google a
  sign-in made for GNOME's own identifier. Too much for a list of events (R-6.16.3's rule, applied here: off costs nothing).
- **OAuth for Google and Outlook** needs an application registered with each company, its review, and a secret in a public repository. Both give every person
  a private address of each calendar in iCalendar form, read only, which asks for none of that.
- **CalDAV** (RFC 4791) is what iCloud, Nextcloud, Fastmail and most others speak, with an app password.
- **libical** is on the system already, through `bluez-obex` (Connect's contacts). It knows how events repeat, and it is a C library that reads what strangers write.

## Decision

1. **Read only.** Events are neither created nor changed here, and no request that could write is ever sent. Who wants to write uses their calendar's app.
2. **One program, no service.** `grassfield-agenda` (C++, `apps/agenda`) is run by the shell and by Settings with a verb, answers one JSON object and ends. No D-Bus
   name, no window, no unit. Without an account nobody runs it. The shell asks for a refresh every half hour while there is one; the events are read from what is kept, without
   the network.
3. **Three kinds of accounts.** A CalDAV server with a user name and a password; the address of a calendar (`https`, `webcal`), as Google's "secret address in iCal format" and
   Outlook's published link; a file. No sign-in to Google or Microsoft (OAuth).
4. **Where a password goes.** `https` only, with a certificate the system trusts, and no exception to accept one: an address in clear is refused. The password goes to the
   server the person typed (scheme, name and port) and to no other: a redirection to another server is not followed. One exception, written in the code: iCloud, whose
   `caldav.icloud.com` sends to `pNN-caldav.icloud.com`. A calendar's address carries nothing of the person in its headers, so its server may send to another one, still in `https`, on
   port 443, if that one is of the internet and not in a network this computer is on: the name is looked up once, the address is checked, and the request goes to that address, under the name for the
   certificate. A proxy looks the names up itself: behind one, an address that is written is checked, and where a name leads is the proxy's to say. No cookie, no cache, no other way to sign in than Basic.
5. **Secrets are in the Vault**, schema `org.grassfield.Agenda`: the password, or the whole address of a calendar, since whoever has it reads the calendar. Of such an
   address the state keeps the server's name only. A request reaches the program by its standard input. A refresh nobody asked for never has the Vault ask to be unlocked: the
   account says "locked". A password that was refused is not tried again by itself for six hours: servers lock an account for less.
6. **What strangers write is read apart.** The process that knows a secret and speaks to servers cuts the texts itself, line by line (`ical.cpp`), reads the XML with Qt's reader and
   never calls libical. libical runs only for `events`, which reads neither the Vault nor the network. Texts, answers, times and repetitions are bounded. Each account is
   read by a process of its own, the same program run by itself with the account's id, with its own bounds of time and memory: a calendar that takes them all costs its own account, not the next. One process
   that counts what each account takes is not enough: a single call of libical or of the XML reader cannot be stopped from inside. No secret goes between the two: the one that needs it asks the Vault.
   An answer that is not whole says so (`partial`). Within an account, the events share the time and the places in the same way: an event that repeats all the time does not
   hide the others, nor does an object of a server that holds many. What many events repeat, such as their time zone, is worked out once.
   **An hour is never guessed** (chosen by delegation): a wrong hour is worse than a missing event. When nobody can say what a time zone is, what is on its clock is left out and `partial` says so,
   and nothing takes the clock of this computer or UTC in its place (AG15). The name of a place is used even when the text describes it otherwise: the system's zones are kept up to date, a
   calendar's text may be years old. A name of one word (`EST`) may be a program's own, so what the text says of it comes first, and the computer's zone is not used when that is not understood. The hour in a zone's rule is read.
   A line that says when, and that cannot be read, is not passed over either: what it leaves unknown is left out (AG16). One exception: a date to take
   away that cannot be read does not hide the event, which is shown with all its dates, and `partial` says so. Real meetings that are missing are worse than one date that comes back.
7. **Little is kept.** Of an event: its title, place, times, repetitions, the person's own answer and the meeting's address. Never its description, the addresses of the
   others, an attachment or an alarm. Seven days back, sixty ahead, and only the calendars that are shown.
8. **A meeting's address is offered only for known services** (a closed list, `ical.cpp`): anyone can send an invitation, and a button that joins is no place for
   an address of their choice. The whole path must have the shape of a meeting of that service, since these sites have other pages too.
9. **In Settings it is named Agenda**, in both languages, with its own page: it is not an account of Grassfield nor of the system. Another company's service keeps its name there
   (R-4.8.6): the names are given apart from the translated texts, iCloud's among them.

## Consequences

- A new direct dependency, libical (MPL-2.0 or LGPL-2.1), linked by this program alone and not bounded in version: with another major version the agenda stops until it is built again, and
  nothing else does.
- Google's and Outlook's addresses are updated by those companies when they want to: a change made there may take hours to come here. An event made on a CalDAV server comes with
  the next refresh.
- A Google account has one address for each calendar: each is an account here.
- One process more for each account, at each reading and each time the events are asked for.
- On a network that has IPv6 alone and reaches IPv4 by translated addresses (NAT64), an address that leads to a server without IPv6 is not followed.
- A change made to "this event and the next ones" by the old way of RFC 5545 (`RANGE=THISANDFUTURE`) is not worked out for the next ones: they are left out, which is said. A program that
  ends the event and makes another one instead is read whole.
- Not handled: `RANGE=THISANDPRIOR`, which RFC 5545 took away, read as a change of that one; the length of a time added as a period (`RDATE;VALUE=PERIOD`), which has
  the event's; a text that ends between two events, which is read as a whole one; a time without its seconds, which is read as a whole day; an event that says twice when it begins, of which the last
  one counts; Digest sign-in; a server with
  its own certificate, which has to be one the system trusts; a damaged event that lost its repetition or its length, which is taken for a single or a short one, and is not
  said to be missing once that one is over; an empty `RRULE`, which says the calendar is incomplete.
- Settings › Users no longer says that Grassfield reads no calendar; mail stays Thunderbird's.

## Not verified

No account at Google, iCloud, Outlook, Fastmail or Nextcloud was reached: the shapes of their texts and answers are written by hand in the tests, from their documentation and the
RFCs.
