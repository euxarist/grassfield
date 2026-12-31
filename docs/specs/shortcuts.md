# Keyboard shortcuts spec · shell-engineer · 1.0

## Purpose
One place that says how a key of the session is chosen, on any keyboard, and what the person is told of it. The actions themselves
belong to their modules (`tiling.md`, `stages.md`, `switcher.md`, `osd.md`…); the words are ADR-0098 (Super is the command key of the
applications, Super with Ctrl is the shell's) and the owner's decisions Q-83 and Q-61.

## Functional requirements
1. **KS1 A sign follows the keyboard.** A shortcut named by a sign (`-`, `=`, `+`, `/`, `,`, `[`, `]`) is on the key that carries the sign,
   with Shift where the keyboard needs it: Super+/ is Super+Shift+: on a French keyboard, Super+Shift+7 on a German one. `=` and `+` are one shortcut
   (zoom in): where neither is a key of its own, + is taken with Shift. The keypad's + and − zoom too.
2. **KS2 A place follows the hand.** The digit keys, the tiling quarters (U I J K, and L beside them) and the key above Tab are bound by
   their place, so they are the same keys on every layout. The digit is where the layout has it (0 is beside 1 on a Hungarian keyboard).
3. **KS3 One key does one thing.** Where a sign and a place meet on one key, the sign has it. The digit is then typed as everywhere on that
   keyboard, with Shift: on a French keyboard the sixth digit key is `-`, so Super+- zooms out and Super+Shift+6 is the sixth tab. Where
   another shortcut's letter is on one of the quarters' keys (BÉPO, Dvorak), the five go by the letters U, I, J, K and L.
4. **KS4 Back and Forward** are Super+[ and Super+] where these are keys of their own; else the two keys right of P (^ and $ in French), of L
   (ö and ä in German, whose + is right of P) or the first free pair.
5. **KS5 The application receives what the person means**: the digit, with Shift where the layout types digits so (Ctrl with the key
   alone would be Ctrl+é, which Qt and GTK do not take for Ctrl+2), or the keypad's digit on a layout that types it neither way. Chromium
   and the applications built on it read the place and refuse the Shift: they get the key alone (`CHROMIUM` in `forwarding.lua`, by class).
6. **KS6 Two layouts.** The shortcuts follow the layout in use, the one the menu bar names, while every layout types Latin letters
   (`input.resolve_binds_by_sym`). With a layout of another script among them, the first layout decides, always a Latin one.
7. **KS7 A letter the layout does not have** (Q on an Esperanto keyboard) goes by its place on a US keyboard.
8. **KS8 Super alone**, pressed and let go within half a second with nothing else, opens Apps; not over a full-screen window. Settings ›
   Keyboard turns it off (`super_alone = "off"`), and Sticky Keys does too: Super let go waits there for the next key, which Apps would take.
9. **KS9 The keys learnt elsewhere.** Alt+F4 closes the window, Ctrl+Alt+Delete opens "Stop an App", Super+F1 shows the shortcuts, and so does F1 on the
   desktop and in Grassfield's own windows except the Terminal (in any other window F1 is that application's help). Settings › Keyboard › "Shortcuts as on Windows"
   (`windows_keys = true`, off as shipped) adds Super+L (lock), D (desktop), E (Files), I (Settings), P (Settings › Displays), V (clipboard history),
   Shift+S (capture) and Super with the arrows (left, right, fill, back to the size before); Ctrl keeps the application's commands.
10. **KS10 The hardware keys.** Volume, brightness and keyboard light as in `osd.md`; Play, Pause, Next and Previous act on the player the bar shows,
    under the lock too; the microphone's key turns it off or on and says so (`osd.md` O11); the keyboard light's and the trackpad's
    keys run Omarchy's commands. **The trackpad off** (audit of 2026-12-25, A11-41): its key, Settings › Trackpad and
    Search do the same thing, by Omarchy's `omarchy-device-touchpad`; the shell follows the file that command keeps and says the change on the
    screen (`osd.md`, O13). Nobody is left without a pointer (`shell/services/Touchpad.qml`): when the last mouse goes, and when a session
    starts without one, the trackpad comes back (the watcher of the kernel's device notices is a kept helper, `shell/lib/KeptProcess.qml`:
    started again, after a pause that doubles from 1 s to 5 minutes, if it ends while the trackpad is off; stability audit of 2026-12-30,
    ST-C06; the same holds for the rfkill watcher, the applications watcher, the zoom's focus reader, the orientation reader and the
    readers of the System Stats popover; `tests/shell/kept_process/`); Settings turns it off only while something else moves the pointer; off by its key or
    by Search with no mouse, the same key or Search brings it back. **The power button** asks: Sleep (the default), Restart, Shut Down or Cancel. Nothing counts down and nothing
    happens without a choice; a second press takes the question away; under the lock the button puts the computer to sleep. (Omarchy
    has logind leave the button to the session: without this it did nothing but the long press, which cuts the power.)
11. **KS11 The Desktops** are numbered as the row shows them, on the display in use: Super+Ctrl+2 goes to "Desktop 2", whatever Hyprland calls it
    (ADR-0070). Past the last Desktop, by its number or by Super+Alt+Right, there is one new Desktop, never a second empty one, as with the
    three-finger swipe. With Shift the window goes along. While the shell restarts, Hyprland's own numbers do.
12. **KS12 The list** (Super+/, and Settings › Keyboard › Keyboard Shortcuts…) shows what the compositor really has (`hyprctl binds -j`), named by the
    keys of the keyboard in use: every action once with its keys, the numbered ones as one row (Super+Ctrl+1…9), nothing that is not
    bound (dictation without a dictation tool, the input sources with one layout). The application in front has its own list beside it when it shares its
    menus (`menubar.md`, "Keyboard Shortcuts"); else the sheet says that it does not.
    The shell makes its list once the compositor answered and the signs of the keyboard (`keysigns.lua`) are read, beside the interface: a
    sheet or a menu that asks for it never waits for the disk, and no key is first named as on another keyboard (stability audit ST-C08;
    `shell/platform/SessionKeys.qml`, `tests/shell/session_keys.sh`).
    The Help sheet takes the keys of its pages from the same answer (`shell/platform/SessionKeys.qml`), and so do Back and Forward in an
    application's menu in the menu bar: its own Ctrl+[ needs AltGr on many keyboards, and Alt+Left is the word before in this session.
    Super with the two keys right of P (^ and $ on a French one) goes back and forward.
13. **KS13 A held key** repeats after half a second (Omarchy ships a quarter: a slow or shaking hand doubled letters); Settings and the
    person's own `input.lua` change it. Hyprland takes at most 2000 ms, and so do the file and Settings.
14. **KS14 A slow start** loses no shortcut. Hyprland 0.57 stops a configuration that takes more than 1.5 s to read and goes on with what it read; the
    shortcuts come late in it. `config/hypr/grassfield/whole.lua`, loaded first, sees it once the reading has ended and has it read again
    (everything is in memory by then), after 1, 10 and 60 s, three times at most in a row and by one command at a time; a reading that came to its end starts the count again (`tests/shell/config_whole.sh`).
15. **KS15 The person's own shortcuts** (ADR-0097, `config/hypr/grassfield/shortcuts.lua`) are applied to the keys KS1 to KS7 chose for the keyboard in
    use, not before: a change is known by the action and the key it has there (on a French keyboard Super+Shift+: for the list of shortcuts),
    and `keys.lua` says which names are one key. The other keys of an action (a second layout's, Alt+F4, F1, the keypad's) go with the first
    one. Changing a shortcut never moves another one: the keys are chosen as if nothing had changed, then a key given to an action is
    its alone. What can change is the same list for both sheets: all but the held keys (Super+Tab…), the pointer, the runs of digits
    and the commands of the application in front. The keys of the captures can change too (`system.lua` binds them as `bindings.lua` does; the
    keypad's go with them). Ctrl+Alt+F1 to F12 are the consoles' and never a shortcut.
16. **KS16 Three actions never lose their keys** (cahier des charges R-6.14.11): Lock (Super+Ctrl+Q), Stop an App (Super+Alt+Esc and
    Ctrl+Alt+Delete) and the end of a recording (Super+Ctrl+Esc). The person's keys are added to theirs; none of them can be switched off, nor can
    its keys go to another action, whether Settings wrote the file or not: `shortcuts.lua` holds the rule for the session (`KEPT`), `OwnShortcuts.js`
    for the lists (`keeper`), and `tests/shell/own_shortcuts.sh` holds them to the same answers.
17. **KS17 The keys are recorded in Settings, nowhere else** (R-6.14.11, R-6.14.12; Q-76). In Change… (`ShortcutChangeSheet.qml`) the person presses the
    keys together in the box, or ticks the ones to hold and types the last one alone. The box reads keys only while it has the keyboard, like
    any field of a window. Hyprland takes most shortcuts before an application sees them, so while it records Settings asks the
    compositor to leave the session's shortcuts aside for that window (`src/shortcutinhibitor.h`, `zwp_keyboard_shortcuts_inhibit_manager_v1`,
    what a remote desktop uses): ten seconds at most however many keys are pressed (`settings.chordRecordMs`), and no longer once the box
    loses the keyboard, the sheet closes or Settings ends. A click on the box records again. A key that is taken is then answered in words, by the name of
    the action that has it; where the compositor does not offer the request, it does what it does and the ticks are the way. A letter is written by the key it is on in the first input source, where Hyprland looks for
    it, whichever layout is in use (`OwnShortcuts.pressedKey`, `keysigns.lua`); a digit and the keys bound by their place, by their place.
    Tab, Escape and Return alone stay the sheet's.
18. **KS18 One file, one list.** The person's changes are in `shortcuts.lua` beside `keyboard.lua` (ADR-0097) and nowhere else: Settings writes it, the
    session applies it, the menus and the pages of Settings that name a key read it (`SessionConfig.menuShortcut`, `ShortcutKeys.qml`). Nothing in it can run.
    The order of its lines says why an action is without keys: after the line that took them, it has them again when that one gives them up; before all the
    others, the person switched it off and it stays off (`OwnShortcuts.change`). Put All Back is taken back with Undo, in its place, until another shortcut
    is changed or the sheet closes.

19. **KS19 The commands of Search** (ADR-0097, amendment of 2026-12-27) have the keys the person gives them, and none of Grassfield's. Their line is
    `{ "search:<id> <name>", "", "<keys>" }`: the id tells the command, the name is what the lists show, in a group of their own and never
    translated. Search leads to the box that takes the keys (Tab on a command, Keyboard Shortcut…); the rules KS15 to KS18 are the same. Turn Off, Put All Back,
    and deleting a kept command, a Mise en Place or a layout remove the line; for one of these renamed or deleted, the shell changes its line and no other
    (`SessionConfig.renameCommands`). The shell and Settings each read the file again just before they write, and write nothing when it cannot be read. The
    box says which command its keys will run, by its id (for a kept command, that it is one), and starts with no key ticked: any program can open it, with a name of its choice. What the key does:
    `command-palette.md`, section 3.10.
20. **KS20 Log out needs no shell** (stability audit of 2026-12-30, ST-L02). Super+Shift+Q, a key no application's command uses here (`forwarding.lua`
    forwards no Shift+Q), is the compositor's own bind: while the shell answers it opens the Grassfield menu, where Log Out… asks as always; when the
    shell does not answer within 5 s (not running, stopped in safe mode, hung) it runs `grassfield-session-end logout`, the menu's own path: every app
    is asked to close and may keep its window to save, then the session ends. Never under the lock, and in a real session only. It is in the list of
    KS12 and can be changed as any other (it is not one of the three of KS16, which the cahier des charges names); the notices of the liveness probe
    and of the loop detector name Super+Shift+Q (`security.md`, "Lock coverage"). `tests/shell/shell_watchdog.sh` holds the notice to the bind.

## Interfaces
- `config/hypr/grassfield/keys.lua`: the choice (KS1 to KS7), used by `bindings.lua` and `forwarding.lua`. `keysigns.lua` is generated from
  xkeyboard-config by `scripts/dev/gen-key-signs.py`: the sign of each key, alone and with Shift, on every Latin layout Settings offers. A
  layout that is not in it (the person's own) has the signs Hyprland finds and the places of a US keyboard.
- `keyboard.lua` (`settings.md`, Keyboard): `desktop_keys`, `super_alone`, `windows_keys`, `repeat_rate`, `repeat_delay`, `kb_layout`, `kb_variant`.
- IPC targets the keys call: `security.md`, "IPC surface".

## Tests
`tests/shell/key_layouts.py` presses the session's binds on every layout Settings offers, as Hyprland matches them: one action per press, every
action reachable, the right digit or sign received, two layouts at once. It keeps `tests/unit/data/binds.json`, which the list's tests read
(`tst_settingsstore.qml`, `tst_shortcutlist.qml`). Also `bindings_forward.sh`, `bindings_inprocess.sh`, `session_input.sh`, `tst_shortcuts.qml`,
`tst_windowtiling.qml` (`desktopTarget`), `tst_settingskeyboard.qml`; `config_whole.sh` (KS14);
`own_shortcuts.sh` and `tst_ownshortcuts.qml` (KS15 to KS17: on French, on two layouts, the two lists alike, the keys that stay, the recording
and its end); `tst_shortcutlist.qml` (the list and the application's beside it); for KS19 also `tests/shell/search_keep.sh` and `tst_searchactions.qml`.

## For the R12 review
`shortcuts.lua` is read by the compositor's configuration at each reload, and any program of the person can write it, as it can `user.lua`, which
Hyprland runs. It can change which keys start an action the session already has, and give keys to a command of Search, by its id: the shell runs it only through the
catalogue of Search, as its row does (what destroys or ends the session still asks), and `search run` runs none that has no line here. The names of the commands reach
Hyprland as descriptions, read by a fixed pattern. It cannot run anything, name a program or an argument, take a key from the three actions of KS16, or make a
shortcut work under the lock that did not (the options of a bind come from the Lua line, never from the file). The recorder observes no key of another window. One consequence
of the recording, accepted by the owner (Q-76): for those ten seconds at most Super+Ctrl+Q goes to the box, which answers that Lock has it, and does not lock.

## Known limitations
- Fifteen variants (phonetic alphabets without Q or W, layouts for programmers or for one hand) have no key left for one action; the test names them.
- On a Hungarian, a Turkish and a French Canadian keyboard + or / is Shift with the third or fourth digit key, which takes a screenshot: = zooms in, and Super+F1 shows the list.
- An Electron application whose class is not in `CHROMIUM` receives the digit with Shift on a French keyboard, and may not take it.
