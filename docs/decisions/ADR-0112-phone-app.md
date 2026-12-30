# ADR-0112: An app to dial a number

Status: Accepted (asked by the owner, Q-171) · Date: 2026-12-30 · Decider: owner (the need); the lead, by delegation, for the way ·
Amends: ADR-0111 (its first rejected way: "An app of its own, with a keypad and a list of contacts") · Related: ADR-0103, ADR-0040 (app icons)

## Context

ADR-0111 places a call from Search and from Messages, and rejected an app of its own: one more window for something that takes two words. The day after, the owner asked for
"the phone or dial application that shows the keypad to type the number". What was missed: Search shows nothing before one types, so nobody finds there that a number can be
called, and a number read on a paper is dialled by habit on keys that one sees. A person who looks for "Phone" among the apps found nothing.

Ways looked at:

| Way | Why not, or why |
|---|---|
| A dial pad in the menu bar | Still one more thing always there for a rare act |
| A keypad in Search's panel | Search is one field for everything; keys in it would serve one use |
| A window of Messages | It answers "where are the calls?" with another app's name |
| **A small app, Phone** | It is where one looks: Apps, Search, the Dock. A window that is open only while one dials |

## Decision

1. **`apps/phone`**, `grassfield-phone`, `org.grassfield.Phone`: a field, a keypad, Call (`docs/specs/phone.md`). A Qt Quick app in its own process, as Messages, packaged in
   grassfield-desktop. Listed only while Connect is on (R-6.16.3). No service, dependency or language is added; one directory under `apps/`.
2. **The rules of ADR-0111 stay**: a number and nothing else, the phone's own calls only, one at a time, never while locked, the sound here. **No key for `*` and `#`**: they make the codes that
   the service refuses. The window says so when one is typed.
3. **The call stays in the menu bar**: Mute, Keypad, Sound and Hang Up are there for every call, whoever began it. The app does not draw a second one.
4. **One method more on the session bus**, `Callees(words)`: the five people at most that Search gets over its own link. ADR-0111 already accepts that a program of the session can look through
   the contacts five by five; `People(device)` gives Messages a phone's whole list. Nobody is given while the session is locked.
5. **Nothing is kept**: no recent calls. A phone gives its list over Bluetooth with the contacts; reading it is a decision for later, with its own word in `PRIVACY.md`.

## Consequences

- Exception to Q-163, asked by the owner (Q-171).
- Search and Messages keep their calls.
- Not verified: a real phone. Tried with a pretend phone over Bluetooth in the test machine.
