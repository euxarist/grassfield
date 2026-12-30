# ADR-0111: A call is placed from the computer

Status: Accepted (asked by the owner, Q-168) · Date: 2026-12-29 · Decider: owner (the need); the lead, by delegation, for the way ·
Amends: ADR-0103 (section D7, calls: "Not drawn: placing a call") · Related: ADR-0067 (Search and its commands)

## Context

A phone's calls come to the computer over Bluetooth: they are answered, heard and ended here (CN-12, CN-13). To begin one, the person had to take the phone. The owner asked for it on
2026-12-29, with the rest of the calls.

PipeWire 1.6, which carries these calls, has a `Dial` method for the phone's own calls (the Hands-Free Profile's `ATD`). The contacts of the phone are already read for the names of its
calls, in memory (`PhoneBooks`).

Ways looked at:

| Way | Why not, or why |
|---|---|
| An app of its own, with a keypad and a list of contacts | One more app and one more window, for something that takes two words |
| A dial pad in the menu bar | Always there for a rare act; nobody types a number they already have in their contacts |
| **Search**: a name or a number, and the call is a result | It is where people, apps and commands are looked for already (Super+Space). No new surface |
| **Messages**: the person of the conversation | One is already with them: a button in the window's bar |

## Decision

1. **In Search**, a name or a number typed gives "Call Ewa Mensah", with the number and the phone that will place it: five people at most, among the contacts of the phones whose calls
   come here. A person with several numbers has a row for each. "call ewa" and "appeler ewa" put the call first; a noun ("appel", "phone") does not. A number asked for
   comes before the people who only have its digits in theirs.
2. **Return never calls by surprise.** Unless a call was asked for by its word, no call is the best result nor the row that Return runs: the person chooses it.
3. **In Messages**, a Call button for a conversation with one person who has a number.
4. **A number and nothing else.** Digits, with "+" at the start, a length that is a number's: the service refuses the rest, twice (the shell and the service each check). `*` and `#` make codes that change a line's
   settings, its forwarding among them: they are not sent.
5. **The phone's own calls only.** The Hands-Free Profile has no word for another app's: a WhatsApp or a Telegram call is answered here when it comes, and begun in WhatsApp or Telegram.
6. **The sound comes here**, since the call was asked for here, and goes back to the phone when the call ends. "Move" and the rest are those of any call (CN-13).
7. **Never while locked**, nor with a phone whose calls were switched off here (Settings › Connect). One call at a time, whichever phone carries it: during another one, it is refused, and said.
8. **The contacts stay in the service.** The shell gives it what is typed and gets five rows; an app that is given one phone and one number gives no list. What is typed and who is called are written
   nowhere: neither a journal, nor the results Search remembers.

## Consequences

- **A program of the session can place a call, and could before**: PipeWire itself serves `Dial` on the session bus, which does not tell the programs of a person apart. Our service opens nothing
  more, and refuses more: a code, a locked session, a phone whose calls were switched off. No call goes unseen: it shows in the menu bar as soon as the phone says it has begun, with whom. A sandboxed app (Flatpak) reaches neither.
- **The contacts can be looked through** by a program of the session that speaks to the service in the shell's place: five people for each beginning of a name. They were read only to name calls before. The phone gives
  them only with its owner's word, they go when it leaves or when its calls are switched off, and none is given while the session is locked.
- A phone that does not answer, or says yes and calls nobody within 12 s, is said in a notification.
- Exception to Q-163, asked by the owner (Q-168). No service, dependency or directory is added.
- After the 1.0: links that carry a number (`tel:`) in a page, and a number selected in a text.
- Not verified: a real phone. Tried with a pretend phone over Bluetooth in the test machine.
