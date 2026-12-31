# Grassfield Phone (`apps/phone`)

Cahier des charges R-6.16.11 (Q-171), ADR-0112. A number is typed, or somebody is looked for, and the phone connected with Grassfield Connect calls.
The call itself is where every call is: in the menu bar (`docs/specs/connect.md`, CN-12 and CN-13).

## Goals

- Dial a number that is in no contact list and on no page: read on a paper, said by somebody.
- Work from the keyboard alone, and from a touch screen or the pointer alone.
- Say why nobody can be called, and what to do.

## Requirements

- **PH-1.** One field takes a name or a number. Letters look for a contact and take the place of the keys with the people found, five at most; digits are a
  number. The people are those of Search (`Calls::callees`): the contacts of the phones whose calls come here.
- **PH-2.** The keys are 1 to 9, "+", 0 and Delete. They write where the cursor is, and the field keeps the keyboard.
- **PH-3.** **No code.** `*` and `#` change a line's settings, its forwarding among them (ADR-0111, 4): the keypad does not have them, Call stays unavailable
  when they are typed, and the window says that codes are typed on the phone.
- **PH-4.** Return never calls by surprise: with a name typed it chooses the person, whose number then shows under the name; with a number or a person chosen it
  calls, as Call does.
- **PH-5.** A number that is a contact's shows whose it is under the field, before the call.
- **PH-6.** With several phones that can call, a menu says which one will, and a contact is called by the phone that has their number.
- **PH-7.** One window and one instance. Nothing is kept: no list of calls, no number, no name, once the window is closed.
- **PH-8.** The app is in Apps, Search and the Dock while Connect is on, and nowhere otherwise (R-6.16.3), as Messages. Its badge in the Dock counts the
  notifications of an app of its name, as every badge there: the phone's own missed calls among them.

## The window

304 × 488 px at least (`phone.*` tokens). From the top: the phones when there are several, the field, what to type or whose number it is, the keys or the people, Call, and one
sentence when there is something to say. A window made larger keeps this column in its middle.

| State (`stateOf`, `phonelogic.h`) | What it says | What it offers |
|---|---|---|
| `off`: Connect does not answer | Connect is off | Connect Settings… |
| `none`: no phone paired in Bluetooth has calls to give | No phone is connected | Bluetooth Settings… |
| `refused`: its calls are off here | The calls of “Pixel 9” are off here | Connect Settings… |
| `away` | “Pixel 9” isn’t here | bring it near |
| `closed`: near, and its calls do not come | The calls of “Pixel 9” don’t come here | Connect Settings… |
| `opening` | Connecting to “Pixel 9”… | |
| `ready` | the field and the keys | |

With several phones the one nearest to a call says the state. A call that is not placed is said in the window, and why in a notification
(`Calls::place`: the phone refused, another call is going on).

## Interfaces

- `org.grassfield.Connect1`: `State` (its `phones`), `Changed`, `Callees(words)` and `Call(phone, number)`. The service checks each number again, and gives
  nobody and calls nobody while the session is locked.
- The session bus name `org.grassfield.Phone` (`Activate(token)`): a second launch brings the window forward.
- The global menu: File (Call, Close Window) and Edit.

## Non-goals

A list of recent calls (the phone keeps it, and gives it only with its contacts), a contact's page, a call begun in WhatsApp or Telegram (ADR-0111, 5), `tel:` links
(after the 1.0), codes.

## Tests

`tests/unit/phone` (the answers read as data, numbers and codes, the backend with a pretend service), `tests/unit/tst_phone.qml` (the window),
`tests/unit/connect` (`Callees`), `tests/shell/connect_link.sh` (the app is listed while Connect is on), `tests/ci/connect_off.py`.
**Not verified:** a real phone. Tried with a pretend phone over Bluetooth in the test machine.
