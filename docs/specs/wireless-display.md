# Wireless Display spec · shell-engineer · v1

Cahier des charges § 6.23; decision: ADR-0118. Service: `shell/services/WirelessDisplay.qml` (what runs), `WirelessDisplayLogic.js` (what is said and asked, pure); panel:
`shell/overlay/WirelessDisplayPanel.qml` (popup kind `wirelessDisplay`); the output's name: `shell/lib/WirelessOutput.js`.

## 1. What it does

- **WD1** The person chooses a television or another receiver in a list, then **Extend** (one more display, at the right of the others) or **Mirror** (the display the panel is on).
- **WD2** Only receivers that can show a display are listed: Google Cast and AirPlay. Loudspeakers and players of files, which the engine finds too, are left out; those that speak Google Cast by the model they announce
  (section 10). A name and a model come from the
  network: plain text, 64 characters at most, 32 receivers at most. The interface names Google Cast, and calls the others "televisions without Google Cast"; the search words
  know them by the name people type. Two that say the same of themselves are told apart by the end of the identifier each announces ("ends in 1A2B"). A receiver chooses its own
  identifier, as it chooses its name: the mark only tells two lines of the list apart (section 10). Characters that nobody sees (zero width, direction marks) are taken out of the names. Those without Google Cast are listed when
  `doubletake` is installed or can be.
- **WD3** The words say the delay before the choice: "right for a film or slides, not for a game".

## 2. Places

- **WD4** Search: "Connect a Wireless Display" (cast, AirPlay, television, écran sans fil), or "Disconnect the Wireless Display" while there is one.
- **WD5** Settings › Displays › Wireless display: its state, Connect…, Disconnect, and Install… for what is missing when a package repository of this computer has it (`pacman -Sp`, which says what would be taken and takes nothing); otherwise a sentence, and no
  button. The shell publishes `wireless: {phase, name}` in the displays' state
  (`DisplaysFile.payload`); Settings asks it by IPC (`wirelessDisplay open`, `disconnect`).
- **WD6** Quick Settings: a tile once the engine is installed, which opens the panel. It never makes the panel a row higher on a display lower than `quicksettings.roomyHeight` (1366 × 768): there it only takes a
  place left beside Stay Awake (`Model.spareTile`).
- **WD7** The menu bar, while one connects or is connected: an entry of In Progress with Disconnect (`docs/specs/menubar.md` 6), beside the screen-sharing item, which stays truthful: the screen is shared.

## 3. The panel

| It shows | When |
|---|---|
| One sentence, and Open Settings… when Settings can install it | the engine is not installed |
| The list, Extend or Mirror, Connect; "Looking for televisions" while it is empty | the panel opens |
| "Connecting to …" and Stop | after Connect |
| A field for the code or the password | the receiver asks for one (AirPlay) |
| What the receiver shows, and Disconnect | connected |
| Why it did not work and what to do, over the list | a failure; Try Again when the engine itself stopped or the search cannot work |

- **WD8** Up and Down choose, Return connects, Esc closes. The choice follows a receiver, not a place: a list that changes under the keys changes nothing, and after a failure the one that was tried is chosen.
- **WD9** Closing the panel does not end a connection. A failure before the picture opens it again; a connection that ends later is said in a short message on the screen.

- **WD9a** The sound is said before (under the choice, for the receiver chosen) and during the connection (WD21).

## 4. The engine

- **WD10** `cast-helper` 0.5.0, protocol 9, at `/usr/bin/cast-helper` and nowhere else. In a dev session, only the program `GRASSFIELD_CAST_HELPER` names. It is run with no argument, in a scope of its own, and speaks one JSON
  object a line. It ends when the shell ends (its input closes; the kernel tells it).
- **WD10a** `services/wireless-parts.sh` says of `cast-helper` and `doubletake`, when the panel or Quick Settings opens, whether each is there (`/usr/bin`, whoever brought it), offered by a package repository, or neither. The package of the first is
  Grassfield's own, `grassfield-cast-helper`, asked for by that name; Grassfield does not provide the second. A receiver that speaks AirPlay
  alone is asked for only if `/usr/bin/doubletake` is there at that moment; otherwise the panel says what is missing and the engine is asked nothing.
- **WD11** It runs while the panel is open or a display is connected, and is told to stop otherwise. `discover` is on only while the panel shows the list.
- **WD12** What it is asked: `discover`, `start` (the receiver, 1920 × 1080, 30 pictures a second, the sound to the receiver), `pair`, `stop`. Never a token of the portal. For a receiver that speaks both, Google Cast by name. What it says is read field by field; its own sentences are
  never shown.
- **WD12a** What it says is bounded before it is kept: 262 144 characters a line, 4 194 304 characters and 2048 lines in a second. An engine that says more is killed, which ends the connection as a crash does (WD16). The list is shown again ten times a second at most.
- **WD13** Waits: 15 s for the output (a slow computer makes one in 5 s), and as long for Hyprland to read each request, since it forgets one whose asker left; 20 s for the engine to begin, 8 s for it to stop. After that it is stopped, by force if it must.
- **WD14** An engine that ended by itself is not started again until the person asks.

## 5. The output

- **WD15** Extend gives Hyprland a rule (`hl.monitor`: 1920 × 1080, scale 1, at the right), then `output create headless GF-WIRELESS`. The rule is given again after the configuration is read again.
- **WD16** The output exists while the service wants it. Found at any other time it is removed, asked again every half second, 20 times at most: at the end of a connection, whatever ended it, and at the start of a shell that follows
  one that died. The shell's unit removes it when the shell stops for good. Hyprland gives its windows back to the other displays.
- **WD17** It is a display for the person (a menu bar, desktops, windows, the lock) and none for what remembers displays: it is not in the displays' state that Settings reads, nor the main display, nor a reason to keep off a
  display that is turned off in Settings (`grassfield-display-use`). It is called "Wireless Display" wherever a display is named.

## 6. The share, and the network

- **WD18** The engine asks the portal for the screen. For the display just chosen the share picker answers by itself, once: `docs/specs/system-dialogs.md` SP11.
- **WD19** Google Cast: this computer opens every connection; nothing comes in. AirPlay: some receivers call back on UDP 47840 to 47849. The shell opens no port and asks for no administrator; when AirPlay is refused, the panel names
  the ports, "to your local network".
- **WD20** The search is Avahi's (mDNS), and a question to the network for the devices that play files (SSDP, to 239.255.255.250 port 1900; the engine listens for the answers on UDP 47831), both only while the panel shows the list. Without Avahi the panel says that the network cannot be searched.
- **WD21** With Google Cast the engine makes its own sound output the default one: the sound of the **whole computer** goes to the receiver, calls included, and comes back here at the end. Where that cannot be done it is heard in
  both places. With AirPlay it stays here. The panel says which. An AirPlay receiver is told this computer's name, with a code or without: it is in the request that opens the session (`doubletake` 0.7.0).

## 7. Locked session

- **WD22** Nothing connects while the session is locked (`wirelessDisplay open` and `disconnect` answer `locked`). A display already connected stays, and shows the lock as the others.

## 8. Tests

`tests/unit/tst_wirelessdisplay.qml` (what the engine says and is asked, the requests to Hyprland); `tests/shell/wireless_display.sh` (the service and the panel on a pretend engine: a connection as one more display and as a copy, a code, a
refusal, a share not given, a receiver that goes, a package missing, gone at the last moment or not to be had, an engine that says nothing, says too much, crashes or does not end; the output gone and nothing running after each); `tests/shell/share_picker_leave.sh` and
`tst_sharepicker.qml` (SP11); `tst_settingsdisplays.qml`, `tst_searchbuiltin.qml`, `tst_ccmodel.qml`, `tst_displaysfile.qml`, `tst_ongoing.qml`, `tests/shell/display_use.sh`.

## 9. To be seen on real devices

Not tried where this was made: no television, and no graphics card for Hyprland.

1. Settings › Displays › Wireless display › Install…, then Connect…: the television is in the list.
2. Extend: a display more at the right, with a menu bar; a window goes there; the picker does not open; the sharing indicator and the entry are in the menu bar.
3. Disconnect: the window comes back, `hyprctl monitors` has no `GF-WIRELESS`.
4. The same with Mirror, with the television turned off meanwhile, after `systemctl --user restart grassfield-shell`, and after a log out.
5. A film with its sound: the delay, and whether picture and sound go together.
6. An AirPlay receiver: the code, then the picture, with the firewall on.

## 10. Limits

- For a network the person trusts: the picture, and with Google Cast all the sound of the computer, go to the device of the local network that the person chose by its name. On a network shared with people one does not know, a cable is the
  safer way. An AirPlay receiver that asks for a code is known by it.
- The engine does not say whether a Google Cast device has a picture. Google's own loudspeakers are left out by their models' names; another maker's may be in the list, and does not take the picture when it is chosen.
- The list tells two receivers of the same name apart; it cannot say which is in which room.

## 11. Later

- Miracast, behind the same service, after a trial on real cards and televisions (ADR-0118).
- The size of the picture and where the sound goes, as choices.
