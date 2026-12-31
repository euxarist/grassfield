# Profiles and work groups spec · shell-engineer · v1

Cahier des charges § 6.18; decision: ADR-0115. Profiles: `ui/Grassfield/Ui/ProfileRules.js` (rules, shared with Settings), `shell/services/Profiles.qml`, Settings › Profiles
(`ProfilesPage.qml`, `ProfilePage.qml`). Work groups: `ui/Grassfield/Ui/WorkGroupRules.js`, `shell/services/WorkGroups.qml`, Settings › Windows.

## 1. Profiles

A profile is an entry of `profiles.list` (config/schema/grassfield.schema.json). Each field has a value that changes nothing.

| Field | Changes | Leaves it |
|---|---|---|
| `calm` | Calm on or off | `leave` |
| `apps` | the apps allowed during Calm, besides those of Settings › Calm | empty |
| `appearance` | light, dark, automatic | `leave` |
| `wallpaper` | the source and its one value, taken from the wallpaper in use | null |
| `dock` | a Dock of its own: the first time, the one there is; then as the person arranges it while the profile is on | false |
| `awake` | Stay Awake, until the profile ends (or a low battery, or the lock) | false |
| `groups` | windows by work group, on or off | `leave` |
| `set` | a Mise en place, opened when the person chooses the profile | empty |

- **PR1 On and off.** One at a time. From Quick Settings (the Profile tile and its list), Search ("Work Profile", "Turn the Profile Off", which may have a key) and Settings › Profiles.
  A short message on the screen names the one that starts, and says when it ends.
- **PR2 What comes back.** `profile.json` keeps, for each thing the profile changed, the value before and the value set. At the end the value before returns if the thing still
  has the value set; otherwise the person changed it and it stays (`ProfileRules.turned`). From one profile to another, the first state is what is kept. A restart of the
  shell, or of the computer, finds the profile as it was.
- **PR3 By itself.** `hours` (days, from, until; an end at or before the start is on the next day), `network` (the Wi-Fi network in use), `camera` (a program uses the camera through
  PipeWire for `profile.cameraOnMs`; it ends `profile.cameraOffMs` after the last one), `meeting` (an event of the agenda with a meeting address, from its start to its end). The first
  profile of the list with a cause that holds, camera and meeting first, then the network, then the hours. Nothing is watched for a cause that no profile has.
- **PR4 The person's word.** Chosen while another one is on by itself, a profile (or none) stays until that cause ends; then the person's last choice stays on.
- **PR5 The lock.** No profile starts or ends while the session is locked; what is due happens at the unlock.
- **PR6 Editing** the profile that is on applies at once. Removing it ends it.

## 2. Work groups

- **WG1 The group of an app**: the person's own choice (`windows.groups.apps`), else a name of a short list (`WorkGroupRules.NAMES`: a whole word of the desktop entry's id or of the
  address it opens), else its categories, the precise ones first. Nothing says it, or an app of Grassfield: none, and its windows stay where they open.
- **WG2 A new window** (`windows.groups.auto`) goes to its group's desktop, and the view follows when the window is the one in front. Not a dialog, not a window in the Dock, not one of a
  Split View, not while a Mise en place opens: that one has its places. A window the person moves is never moved again.
- **WG3 The desktop**: the first window of a group, alone on a desktop that is no other group's, makes it the group's; otherwise a new one is made. It gets the group's word unless
  the person had named it; renamed, it stays the group's (`work-groups.json`).
- **WG4 The end**: an empty group's desktop that nobody looks at loses its word after `workGroup.emptyMs`, and goes, unless the person renamed it.
- **WG5 Once, for all**: Search › "Sort Windows by Work Group" moves the windows of every desktop, says how many went, and "Undo the Sort" puts them back until a window opens or closes.

## 3. Tests

`tests/unit/tst_profiles.qml`, `tests/unit/tst_workgroups.qml` (the rules), `tests/shell/profiles.sh` (the service: what is set and comes back, the person's word, a restart, the lock).

## 4. Known limits

- A program that opens the camera's device file past PipeWire is not seen, as in the menu bar's indicator (docs/specs/menubar.md).
- A display with a wallpaper of its own keeps it.
- An app whose desktop entry says no category and that is in no list has no group until the person gives it one.
