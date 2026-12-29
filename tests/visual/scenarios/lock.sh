#!/usr/bin/env bash
# Lock screen. Never types into it; the nested session is torn down afterwards (it stays locked).
source "$(dirname "$0")/../lib.sh"
source "$(dirname "$0")/../a11y-lib.sh"
trap 'a11y_stop; "$VS_ROOT/scripts/dev/nested-down.sh"; rm -f "$VS_STATE/session.lang"' EXIT
a11y_session
vs_ipc lock lock
locked() { [[ $(vs_ipc lock status | tr -d '"') == locked ]]; }
vs_must "the lock" locked
vs_sleep 2
# The password field's caret blinks (Grassfield.Ui's PasswordField.qml, not editable here): the field's left end, where it stands before
# anything is typed, is blacked out so two captures never differ by the caret's phase.
read -r x y _ h <<<"$(vs_control "$(vs_shell_pid security)" 'password text' '')"
[[ -n ${h:-} ]] || { echo "visual: not shown: the password field" >&2; exit 1; }
VS_MASK="$((x + 8)),$((y + 6)),$((x + 16)),$((y + h - 6))" vs_capture lock
