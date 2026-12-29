# ADR-0110: The page in front goes on on the phone

Status: Accepted (asked by the owner for the 1.0, Q-167) · Date: 2026-12-29 · Decider: owner (the need, any browser, the 1.0); the lead, by delegation, for the way ·
Amends: ADR-0103 (section D8, "Continue on") · Related: ADR-0034 (the clipboard's helper), ADR-0045 OC-3 (a glyph lent to the clipboard), ADR-0097 (keys)

## Context

A page shared from the phone with KDE Connect already opens in the computer's default browser. The other way there was nothing: "Continue on" stands for the
windows that say what they show (Files, Preview), and for other Grassfield computers only. No browser says which page it shows.

The owner asked for it on 2026-12-29: from the computer's default browser, whichever it is, to the phone's default browser, not from Sanaga alone, and with the 1.0.

Ways looked at:

| Way | Why not, or why |
|---|---|
| An extension in each browser | Chromium's family takes one from a folder or a policy; Firefox and Zen only one signed by Mozilla, with an account and a review each time. Something of ours would run in every page's browser, for one command |
| The accessibility tree | It holds the address, but a browser builds it only when a screen reader is there: every page slows down |
| The session files of the browser | Another format for each, late by up to 15 s, and far more than one page to read |
| The browser's own keys: the address, then Copy | Every browser has them, with the same keys. Nothing is installed. Its cost: the clipboard, which holds what the person copied |

## Decision

1. **The browser is asked as a person would ask it.** On the command, the window in front gets Ctrl+L then Ctrl+Insert (copy; Ctrl+C would stop a
   program in a page that is a terminal), sent to it alone and only while it is the active one, then the keys that give the page its keyboard back where it was: Ctrl+F6 in Chromium's family, Ctrl+F then Esc in Firefox's, Esc elsewhere. The page itself receives none of these last ones. (Tried with Chromium 159 and Firefox 162.)
2. **The clipboard is lent, and given back.** The clipboard's helper, started for this one reading (`--address`), puts aside what is copied, in all its types,
   and gives it back once the address is read, as it does for an emoji (ES-7). Neither the history nor Connect takes that copy for one of the person's.
3. **Only that window's copy is an address**: the process that wrote it must be the window's (the compositor, for an X11 window), it must be one line, and http or https
   without a password in it. Another program's copy at that moment stays on the clipboard, and no page leaves unless its address came before.
4. **A page that the browser says is private stays here.** Chromium, Firefox and Sanaga mark what is copied in a private window as a password; what is so marked is never read
   (R-6.16.5). It is said. A browser that does not mark it (Firefox ESR 140 and what is built on it, GNOME Web, Falkon, qutebrowser, by their sources) cannot be told apart: its page
   goes to the device the person chose, as asked. The feature is not closed to them for that; PRIVACY says it.
5. **Only on a command, one page at a time.** A row for each device in the Window menu ("Continue on “Pixel 9”"), and Super+Ctrl+B. Nothing is read before, nothing
   follows the person from page to page, and no address is written in a journal, a file or a setting.
6. **It goes where files may go**: the permission "Files" of the device, asked of nobody a second time. On a phone the engine's own "share a link" opens the page in
   its default browser. Another Grassfield computer shows it with a button, as for a document: nothing opens there by itself.
7. **Which app is a browser** is what its desktop entry says (`WebBrowser`). A web app in its own window is none: it has no address to give.

## Consequences

- It works the day a new browser is installed, without us.
- A page that takes Ctrl+L for itself (an editor in a page) gives no address, which is said after 6 s; or its own selection, and when that is an address, it is the one that leaves. A page
  could do it on purpose: it can also send its visitors elsewhere without that, so the device's browser is no worse off.
- For those 6 s at most the clipboard is lent: a link copied by hand in that same browser is taken for the page's; what another program copies stays. Once the clipboard is given back nothing is
  taken back any more, so a browser that answers later than that leaves its address on the clipboard, as a copy. The primary selection (the middle click) holds the address afterwards: that is what the browser does with a selection.
- KDE Connect on Android opens a page at once when it is in front; when it is not, Android has it show a notification to tap. On an iPhone it must be open. This is
  theirs, and the computer cannot see it: it says "Sent", not "Opened".
- Exception to Q-163, asked by the owner (Q-167). No service, dependency or directory is added.
- Not verified: a real phone. The engine's part is the one that already sends files and links.
