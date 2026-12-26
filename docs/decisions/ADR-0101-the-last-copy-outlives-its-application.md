# ADR-0101: The last copy outlives the application it was made in

Status: Accepted as built (by the lead's delegation; the owner may reopen it) · Date: 2026-12-26 · Decider: the lead (finding T-05 of the final
tests) · Amends: ADR-0034 (the helper runs with the history off too, and reads the last copy) · Related: ADR-0064 (the helper keeps the
clipboard it serves), ADR-0100 (an everyday action does not lose work) · Security review: R12

## Context

On Wayland the application that made a copy holds the data. When it closes, the compositor empties the clipboard: files copied in Files
are gone with its last window, and Paste is greyed. Neither Omarchy nor Grassfield had anything that keeps the clipboard. The history has
the item, one step away and only when it is on.

What the compositor says does not help: Hyprland 0.57.2 sends the same event, a selection that is null, when the client ends and when it
empties the clipboard, and the old offers are dead in both cases (`SeatManager.cpp`, `setCurrentSelection`; `ExtDataDevice.cpp`). Offering
the copy again in every case would bring back what a person, a password manager or `wl-copy --clear` has just removed.

## Decision

1. **The history's helper keeps the last copy**, in memory only, with the history on or off. One process, one read of each copy: a second one
   would make every application answer twice. It runs from the start of the session with `--keep-only`: no store is read, written or
   deleted until the shell tells it the history's settings (`H`). Turning the history on or off no longer starts or ends a process, so
   the clipboard it serves stays.
2. **Whose copy it is comes from the kernel.** The first type of a copy is read through a socket pair with `SO_PASSCRED`: each byte comes with
   the process that wrote it. Only an application with a window counts (the shell names their processes with its answer). For an X11
   application the compositor writes: it is the X11 window in front. The process is held by a pidfd.
3. **When the clipboard becomes empty**, the copy is offered again if that process has ended, or ends within 10 s (the kernel tells it, nothing
   polls). It stays empty if the application still has a window after 150 ms, or is still there after 10 s: it emptied the clipboard
   itself.
4. **What is never kept**: what the history never reads (a password's hint, a protected application in front, an authorization, a locked
   session), and the copies of programs without a window. `wl-copy`, which `pass -c` runs, serves by itself and ends when the clipboard is
   emptied: its end says nothing.
5. **What is offered again** is what was read, byte for byte: the text and its HTML and RTF, one picture (PNG, JPEG, WebP), the files'
   list with GNOME's and KDE's marks, so that a cut stays a cut; the limits are the history's (16 MiB for a picture).

## Rejected

- *Always offer it again*: brings back what was removed on purpose.
- *Ask `unix_diag` whether the application's connection is still open*: exact, but it depends on a kernel module, and the pidfd answers the same
  question a moment later.
- *A keeper process of its own*: two readers of every copy, the memory twice.
- *Take the clipboard at each copy* (what some clipboard managers do): the application's own formats would be lost while it is open.

## Consequences

- The helper runs in every session. With the history off it has no timer and does nothing between two copies.
- With the history off, Grassfield now reads the last copy. It stays in this process's memory until the next copy and reaches neither the disk, nor
  Search, nor a log, nor a core file: the helper allows none (`RLIMIT_CORE` 0, `PR_SET_DUMPABLE` 0).
- A kept copy has no end of its own: it stays until the next copy or the end of the session, as it does while its application is open. An
  end (30 minutes) was weighed; it would make a later Paste do nothing, without a word (Q-128).
- An application's own formats (a spreadsheet's cells) end with it: the text and its HTML remain.
- After a restart of the shell, the copy that is on the clipboard is not known: it is kept from the next one on.
