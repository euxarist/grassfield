#!/usr/bin/env bash
# Overview with four foot windows of different sizes.
source "$(dirname "$0")/../lib.sh"
source "$(dirname "$0")/../a11y-lib.sh"
trap a11y_stop EXIT
a11y_session
vs_foot 'Terminal 1' 50x12
vs_wait_clients 1
vs_foot 'Terminal 2' 60x16
vs_wait_clients 2
vs_foot 'Terminal 3' 70x18
vs_wait_clients 3
vs_foot 'Terminal 4' 80x20
vs_wait_clients 4
vs_ipc overview open
for n in 1 2 3 4; do
  vs_must "Terminal $n in the Overview" a11y_find "$(vs_shell_pid)" '(push )?button' "^Terminal $n\$" --wait 0
done
VS_SETTLE=2 vs_capture overview
