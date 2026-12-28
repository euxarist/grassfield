#!/usr/bin/env bash
# Dock (horizon line) with the pointer on its second tile: the veil behind the icon and the app's name over it.
source "$(dirname "$0")/../lib.sh"
source "$(dirname "$0")/../a11y-lib.sh"
trap a11y_stop EXIT
a11y_session
vs_ipc dock form horizon
vs_sleep 1
read -r x y <<<"$(vs_ipc dock centre 1 "$VS_OUTPUT")"
vs_pointer abs "$x" "$y" >/dev/null
vs_must "the name of the tile under the pointer" a11y_find "$(vs_shell_pid)" 'tool tip' "$(vs_name Apps)" --wait 0
VS_NOPARK=1 vs_capture dock
