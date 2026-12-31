# ADR-0118: Wireless Display

Status: Accepted (asked by the owner, Q-174) · Date: 2026-12-30 · Decider: owner (the need); the lead, by delegation, for the way · R12: the share
picker answers one request by itself (section 4) ·
Related: ADR-0035 D-6 (the share picker), ADR-0052 (In Progress), ADR-0044 (the main display), ADR-0031 (Settings › Displays), ADR-0045 (optional programs), ADR-0103 D5 (the firewall)

## Context

The owner asked to be able to "connect an external display without wires". Three ways exist in homes and meeting rooms: Google Cast (televisions with Android TV or Google TV, and
Chromecast), AirPlay (Apple TV and many televisions) and Miracast (Windows' way, over a Wi-Fi link of its own). None is in Hyprland, Quickshell or Omarchy. A display that receives the picture this
way shows a video of the screen, coded here and decoded there, and therefore late: the engine asks a Google Cast receiver to show each picture 200 ms after it was taken.

## Decision

1. **The work is done by a program of its own**, `cast-helper` (MIT, one Go binary, version 0.5.0, its protocol 9), which the person installs. It speaks Google Cast by itself and AirPlay through
   `doubletake` (LGPL), a second optional program. It is an `optdepends` of the package, never a dependency. The shell runs it as its child, talks to it on its standard input and output, one JSON object a line, and knows nothing
   of either protocol. All of it is behind one service, `shell/services/WirelessDisplay.qml`: another engine changes that file and `WirelessDisplayLogic.js`.
2. **Extend or mirror.** Extend: Hyprland makes an output with no display behind it (`hyprctl output create headless`), 1920 × 1080, at the right of the others, and the engine takes its picture. It
   is an ordinary display for the person: a menu bar, desktops, windows. Mirror: the engine takes the picture of the display the panel was opened on; nothing is made.
3. **Off means that nothing runs.** The engine, and with it the search on the network, runs while the panel is open or a display is connected. No service, no unit, no timer.
4. **The person is asked once.** The engine asks for the screen as every app does, through the desktop portal, which starts Grassfield's share picker. For the display the person has just chosen
   in our panel the picker answers by itself. It does so only when all of this holds, and otherwise it opens as for any app, with nothing chosen beforehand:
   - the panel has given leave, at the click on Connect (or on the receiver's code), for one output and one process, ten seconds at most;
   - exactly one request waits at the portal's backend, read from the session bus by the monitor the picker already has;
   - the portal itself sent it, and the session it is for was opened by our process, or by one our process started (`doubletake`). The portal writes the asking connection's name in the session's
     path; the bus says which process has that connection, the kernel which one started it. None of it is said by the app;
   - the output is there. The answer gives that display and never the token of a lasting choice; the leave ends with it.
   A request of another program meanwhile opens the picker as ever, and so does ours when several wait: the picker cannot tell which one it is open for. The leave stays for the request it was given for, and the picker says in one
   sentence whether the wireless display asks. Our program never gets a lasting permission, even from the person's own answer: "Remember this choice" is not there for it. The menu bar's sharing indicator stays on for the whole connection: the screen is being shared, and it says so.
5. **Everything is given back** at each end: asked, failed, the receiver gone, the engine dead, the shell restarted. One rule does it: the output exists while the service wants it, and is removed
   whenever it is found otherwise. The windows on it go back to the other displays, which is Hyprland's own doing.
6. **That output is no display of the person's.** It is not in Settings › Displays, in the remembered combinations, or the main one; a display that Settings turned off does not stay off because of it.
7. **The firewall is not touched.** For Google Cast the computer opens every connection, and the answers come back on them. Some AirPlay receivers call back (UDP 47840 to 47849): when AirPlay fails, the panel says which ports
   to open, to the local network only. Grassfield does not open them, by a helper or otherwise, before a trial on such a receiver shows that it is needed.
8. **The words are honest**: a picture that comes late suits a film and slides, not a game. The panel says it before the choice.

Ways not taken:

| Way | Why not |
|---|---|
| Miracast in this version | It needs a Wi-Fi link of its own to the receiver (Wi-Fi Direct), made by the network card beside the connection in use. Whether that works depends on the card, its driver and the Wi-Fi service, and nothing of it could be tried here. A trial on real cards and real televisions comes first; then it comes behind the same service |
| Our own sender for Google Cast | Months of work on an undocumented protocol, for what an MIT program does |
| GNOME Network Displays | An application made to be used by its own window: a second way to do the same thing beside the shell's (not tried) |
| Asking the picker's question again | The person has just said which display, in our own panel: a second question teaches them to click without reading |
| A saved token of the portal | It would let the engine take the screen again without a click |
| A place in the arrangement of Settings › Displays | The output does not exist when nothing is connected; an arrangement kept for it would move the real displays |

## Consequences

- Two more programs may be installed. Neither is in Arch's repositories or Omarchy's; both are in the AUR, which Omarchy's `omarchy-pkg-add` does not read.
  - `cast-helper`: Grassfield's own repository offers it from 1.0.0-rc21 on, as `grassfield-cast-helper`, which provides `cast-helper` and installs `/usr/bin/cast-helper`. Settings asks for it by that name, for pacman takes a
    package named `cast-helper`, from any repository, before one that provides the name. One already installed from elsewhere works as well: the program is looked for at its path.
  - `doubletake`: not provided by Grassfield.
- Settings › Displays offers each only when a package repository of the computer has it, installs it through Omarchy's command, in a terminal, and says it plainly otherwise; televisions without Google Cast are not listed on a
  computer that has no `doubletake` and cannot install it.
- The shell looks for `/usr/bin/doubletake` just before it asks for a receiver that speaks AirPlay alone, and asks for Google Cast by name where a receiver speaks both.
- `PRIVACY.md`: the search on the network and the picture sent to the receiver, both only while asked.
- For the security review (R12): the leave of section 4 (`SharePicker.allowOnce`, `portal-caller.sh`), and a program outside the package that reads what devices of the network send. It runs as the person, as a browser does.
- With Google Cast the sound of the whole computer goes to the television, calls included: the engine takes the place of the default output. With AirPlay it stays here. The panel says it before and during the connection. Which
  one is not a choice yet.
- Tried without a television: the engine's search and its refusals. The picture on real receivers is the owner's trial (`docs/specs/wireless-display.md` section 9).
