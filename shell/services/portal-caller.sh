#!/bin/sh
# portal-caller.sh NAME: who asked the portal to share the screen (docs/specs/system-dialogs.md SP11). NAME is a unique name of the session bus.
# Prints "<the portal's own unique name> <process of NAME> <its parent>", or nothing when one of them is not known. The bus itself says all three
# but the last, which the kernel does: nothing here comes from the app.
case $1 in :[0-9]*) ;; *) exit 0 ;; esac
bus() { timeout 1 busctl --user call org.freedesktop.DBus /org/freedesktop/DBus org.freedesktop.DBus "$1" s "$2" 2>/dev/null; }
portal=$(bus GetNameOwner org.freedesktop.portal.Desktop | sed -n 's/^s "\(:[0-9.]*\)"$/\1/p')
pid=$(bus GetConnectionUnixProcessID "$1" | sed -n 's/^u \([0-9]*\)$/\1/p')
[ -n "$portal" ] && [ -n "$pid" ] || exit 0
parent=$(sed -n 's/^PPid:[[:space:]]*\([0-9]*\)$/\1/p' "/proc/$pid/status" 2>/dev/null)
[ -n "$parent" ] && echo "$portal $pid $parent"
