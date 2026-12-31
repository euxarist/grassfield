# ADR-0115: Profiles, and windows by work group

Status: Accepted (asked by the owner, Q-174) · Date: 2026-12-30 · Decider: owner (the need); the lead, by delegation, for the way ·
Related: Q-42 (Calm is one mode), ADR-0079 (Mise en place), ADR-0070 (named desktops), ADR-0094 (steps), ADR-0020 (settings)

## Context

The owner asked for "smart profiles: Work, Development, Meeting, Personal, that adapt notifications, applications and the mood of the desktop", and for "windows organised by
themselves in work groups: development, administration, communication, research, and so on".

What exists changes one thing at a time: Calm with its hours and allowed apps, the appearance, the wallpaper, Stay Awake, a Mise en place. A command kept in Search runs up to
eight steps, but ends there: nothing comes back when the work ends, and nothing starts it. Windows are grouped by app (Plateaux) or put in place by hand (Mise en place).

## Decision

1. **A profile is a name over settings that exist.** It says for each one "leave", or a value: Calm and the apps allowed during it, the appearance, the wallpaper, a Dock of its
   own, Stay Awake, the windows by work group, a Mise en place to open. It adds no second mode: Calm stays the one that holds banners (Q-42).
2. **What it changed comes back.** The state before is kept with the profile. At its end, or at the next profile, each thing returns, except what the person changed
   meanwhile: that is their choice and stays. The Dock differs: what they arrange in it while the profile is on belongs to the profile.
3. **It may start by itself**, when the person says so for that profile: at hours, on a Wi-Fi network, while the camera is in use, during a meeting of the agenda. What happens
   now (camera, meeting) comes before where one is, and that before the hour. **The person has the last word**: turned off, or changed for another, while the cause lasts, it
   does not come back before the cause ends and starts again. It never starts nor ends while the session is locked.
4. **Started by itself, it opens no app** and moves no window that is there: a Mise en place opens only when the person chose the profile.
5. **Four come with Grassfield** (Work, Development, Meeting, Personal), all off, none started by anything. Twelve at most.
6. **A work group is a named desktop** (ADR-0070). A new window goes to the desktop of its app's group, made when the first one comes, gone with the last one. Six groups:
   Development, Administration, Communication, Research, Creation, Leisure.
7. **The rule can be read and corrected.** The group comes from the categories of the app's own desktop entry, or a short list of names for web apps, which have none. Settings
   › Windows lists the apps the person decided for, with the usual group of the one they add; their choice wins. Grassfield's own apps, dialogs, and apps that no rule names stay where they open.
8. **Off by default.** Search has "Sort Windows by Work Group", which does it once for the windows there are, and "Undo".

Ways not taken:

| Way | Why not |
|---|---|
| Hyprland's window rules | They know a window's class, not a group; a file to write and to reload at each correction, and no way to say "a new desktop" |
| Plateaux by group instead of by app | They need the compositor extension, live on one desktop and are not kept from one session to the next |
| Groups found by a model, from titles or contents | Titles say what the person reads; a rule that cannot be read cannot be corrected |
| A second Calm for each profile | Two modes that hold banners are what Q-42 removed |

## Consequences

- Settings: `profiles.active`, `profiles.list`, `windows.groups.auto`, `windows.groups.apps`. State, private to the person: `profile.json` (what is on, what was before, the Docks),
  `work-groups.json` (the desktop of each group).
- The name of a Wi-Fi network is kept in the settings when the person chooses it as a cause. `PRIVACY.md` says so.
- "During a meeting of the agenda" needs an account of the agenda (ADR-0113); without one it never starts.
- A display with a wallpaper of its own keeps it.
