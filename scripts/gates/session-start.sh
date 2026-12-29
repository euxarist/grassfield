#!/usr/bin/env bash
# Gate P5: from the shell's launch to "usable menu bar and Dock", from the user journal of the real session (ADR-0006, amendment
# of 2026-12-28; owner decision OD-1). READ ONLY: journalctl output is parsed by scripts/gates/session_start.py; nothing is
# started or touched.
#
#   scripts/gates/session-start.sh [--boots N] [--power mains|battery] [--max-s N] [--file JOURNAL.txt]
#     --boots N     the last N boots of the user journal (default 1: this boot)
#     --power P     the power those logins were made on: mains (in Balanced) or battery (in Low Power Mode). Without it, this boot's
#                   login is taken to be on the power of now; several boots or a file have no verdict
#     --max-s N     compare with a bound of one's own too, in seconds; it is never the gate's verdict
#     --file FILE   a saved `journalctl --user -o short-iso-precise` output instead of the live journal
#
# Start: the first start of grassfield-shell.service after the login (uwsm's "Starting <compositor> and waiting while it is
# running" line). End: the shell's "grassfield-shell: usable (...)" line, logged once when the menu bar of every output and the
# Dock of every output that shows one have drawn their first frame (shell/platform/Usable.qml). Printed for each login: that
# time, the total from the login, and every phase. A shell older than the marker leaves no sample: INCONCLUSIVE, never a pass.
# Budget (owner decision Q-166): a median of 4 s on mains in Balanced, 6 s on battery in Low Power Mode. The journal does not say the power
# of a login: run it soon after the login, before a charger is plugged in or out, or say it with --power.
# Needs a journal the caller can read (the Claude sandbox cannot: run it as a bare command).
# Exit: 0 PASS, 1 FAIL, 2 no verdict, INCONCLUSIVE or an unreadable journal.
set -uo pipefail
root=$(git -C "$(dirname "$0")" rev-parse --show-toplevel)
boots=1 max=() file="" power=""
while (($#)); do
  case $1 in
    --boots) shift; boots=${1:-} ;;
    --max-s) shift; max=(--max-s "${1:-}") ;;
    --file) shift; file=${1:-} ;;
    --power) shift; power=${1:-}; [[ $power == mains || $power == battery ]] || { echo "session-start: --power is mains or battery" >&2; exit 2; } ;;
    -h | --help) sed -n '2,/^set -uo/p' "$0" | sed '$d;s/^# \{0,1\}//'; exit 0 ;;
    *) echo "session-start: unknown argument $1 (--help)" >&2; exit 2 ;;
  esac
  shift
done
[[ $boots =~ ^[1-9][0-9]*$ ]] || { echo "session-start: --boots is a positive integer" >&2; exit 2; }
if [[ -n $file ]]; then
  exec python3 -I "$root/scripts/gates/session_start.py" "${max[@]}" ${power:+--power "$power"} "$file"
fi
# shellcheck source=lib.sh
. "$root/scripts/gates/lib.sh"
now=$(gate_power)
if [[ -n $power ]]; then
  echo "P5: $(gate_power_text "$now") now; the logins are said to be on ${power}"
elif ((boots > 1)); then
  echo "P5: $(gate_power_text "$now") now; the journal does not say the power of an earlier login (--power does)"
elif [[ $(gate_condition "$now") == none ]]; then
  echo "P5: $(gate_power_text "$now"): the gate is measured on mains in Balanced, and on battery in Low Power Mode"
else
  power=$(gate_condition "$now")
  echo "P5: $(gate_power_text "$now") now; this boot's login is taken to be on the same power (--power says otherwise)"
fi
command -v journalctl >/dev/null || { echo "session-start: journalctl not found" >&2; exit 2; }
tmp=$(mktemp)
trap 'rm -f "$tmp"' EXIT
# The oldest first: the last login of the input is the one that must have become usable.
for ((b = boots - 1; b >= 0; b--)); do
  journalctl --user -b "$((-b))" -o short-iso-precise --no-pager >>"$tmp" 2>/dev/null || true
done
[[ -s $tmp ]] || { echo "session-start: the user journal is empty or unreadable from here (bare command, member of systemd-journal or adm?)" >&2; exit 2; }
python3 -I "$root/scripts/gates/session_start.py" "${max[@]}" ${power:+--power "$power"} "$tmp"
