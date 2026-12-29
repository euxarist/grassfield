#!/usr/bin/env bash
# Gate A1, the half a machine can say (cahier R-8.2; docs/testing/gates.md): opens the shell's surfaces, every pane of Settings and the
# applications in this tree's nested session, one after the other (a11y-surfaces.txt), and lists the controls a screen reader would
# announce without a name (a11y-inventory.py, over AT-SPI on the nested private bus, never the owner's).
#   A1: PASS   every surface was read and every control has a name        (exit 0)
#   A1: FAIL   a control has none                                         (exit 1)
#   A1: INCONCLUSIVE   a surface did not open, or a program is not built  (exit 2); one that needs what this computer does not have is told apart
#   A1: NO VERDICT     only a part of the surfaces was asked for           (exit 2)
# It says nothing of what cannot be reached at all, of the order, nor of whether a name is a good one: that takes a listening with Orca.
# Usage (bare command, about four minutes; `just gate-a11y`): tests/visual/a11y-inventory.sh [shell] [settings] [app] [--only REGEX] [--all]
#   --only: the surfaces whose name matches; --all: prints every control. The lists are kept in $VS_STATE/a11y-inventory.jsonl.
only="" all=() kinds=()
while (($#)); do
  case $1 in
    shell | settings | app) kinds+=("$1") ;;
    --only) only=${2:?--only needs a regular expression}; shift ;;
    --all) all=(--all) ;;
    -h | --help) sed -n '2,11p' "$0" | sed 's/^# \{0,1\}//'; exit 0 ;;
    *) echo "a11y-inventory: unknown argument $1" >&2; exit 2 ;;
  esac
  shift
done
partial=${only:-${kinds[*]}}
((${#kinds[@]})) || kinds=(shell settings app)
source "$(dirname "$0")/lib.sh"
source "$(dirname "$0")/a11y-lib.sh"
set +e

# The shell exposes its tree only when told to, or when a screen reader runs.
export QT_LINUX_ACCESSIBILITY_ALWAYS_ON=1
vs_session en || { echo "A1: INCONCLUSIVE: the nested session did not start"; exit 2; }
trap 'a11y_stop; vs_kill_clients' EXIT
a11y_start || { echo "A1: INCONCLUSIVE: no accessibility bus on the nested private bus"; exit 2; }
shell=$(dev_live_pid "$VS_DEV/shell.pid") || { echo "A1: INCONCLUSIVE: the nested shell is not running"; exit 2; }

record=$VS_STATE/a11y-inventory.jsonl
work=$(mktemp -d "$VS_STATE/a11y-inventory.XXXXXX")
trap 'a11y_stop; vs_kill_clients; rm -rf -- "$work"' EXIT
: >"$record"
unnamed=0 missing=() absent=()

read_surface() { # <name> <needs> <a11y-inventory.py arguments...>: reads one surface, once it is there
  local name=$1 needs=$2 rc
  shift 2
  env -u DISPLAY DBUS_SESSION_BUS_ADDRESS="$(a11y_bus)" AT_SPI_BUS_ADDRESS="$(a11y_address)" \
    python3 -I "$VS_HERE/a11y-inventory.py" --surface "$name" --out "$record" "${all[@]}" "$@"
  rc=$?
  case $rc in
    0) ;;
    1) unnamed=1 ;;
    *) if [[ -n $needs ]]; then absent+=("$name (needs $needs)"); else missing+=("$name"); fi ;;
  esac
}
wanted() { [[ " ${kinds[*]} " == *" $1 "* && ( -z $only || $2 =~ $only ) ]]; }
fill() { local s=$1; s=${s//\{out\}/$VS_OUTPUT}; s=${s//\{files\}/$VS_FILES}; echo "${s//\{root\}/$VS_ROOT}"; }

while IFS= read -r line; do
  [[ -n $line && $line != \#* ]] || continue
  IFS='|' read -ra fields <<<"$line"
  for i in "${!fields[@]}"; do read -r "fields[i]" <<<"${fields[i]}"; done # without the spaces around
  kind=${fields[0]} name=${fields[1]}
  wanted "$kind" "$name" || continue
  case $kind in
    shell)
      open=$(fill "${fields[2]}") close=$(fill "${fields[3]}")
      if [[ -z $open ]]; then read_surface "$name" "" --pid "$shell" --expect "${fields[4]}" --rest "$work/shell"; continue; fi
      # The menu bar and the Dock stay behind every surface: they are read once.
      [[ -s $work/shell ]] || env -u DISPLAY DBUS_SESSION_BUS_ADDRESS="$(a11y_bus)" AT_SPI_BUS_ADDRESS="$(a11y_address)" \
        python3 -I "$VS_HERE/a11y-inventory.py" --surface rest --pid "$shell" --rest "$work/shell" >/dev/null
      # shellcheck disable=SC2086  # an IPC call and its arguments
      vs_ipc $open >/dev/null
      read_surface "$name" "${fields[5]:-}" --pid "$shell" --expect "${fields[4]}" --beyond "$work/shell" --wait 5
      # shellcheck disable=SC2086
      vs_ipc $close >/dev/null
      vs_sleep 0.7 ;;
    settings | app)
      if [[ $kind == settings ]]; then program=grassfield-settings args=("--section=${fields[2]}"); else read -ra args <<<"$(fill "${fields[2]}")"; program=${args[0]}; args=("${args[@]:1}"); fi
      if [[ ! -x $VS_DEV/build/$program ]]; then echo "$name: not read: .dev/build/$program is not built (apps/${program#grassfield-}/build-direct.sh)"; missing+=("$name"); continue; fi
      # Settings that runs shows the pane it is asked for: one window for all of them.
      [[ $kind == settings ]] || vs_kill_clients
      vs_spawn "$VS_DEV/build/$program" "${args[@]}"
      seen=()
      if [[ $kind == settings ]]; then # its sidebar and toolbar are read once
        if [[ -s $work/settings ]]; then seen=(--beyond "$work/settings"); else seen=(--rest "$work/settings"); fi
        name="Settings, $name"
      fi
      read_surface "$name" "${fields[4]:-}" --program "$program" --expect "${fields[3]}" --wait 20 "${seen[@]}" ;;
  esac
done <"$VS_HERE/a11y-surfaces.txt"

echo
jq -rs '"A1: \(length) surfaces read, \(map(.controls) | add // 0) controls, \(map(.unnamed | length) | add // 0) without a name"' "$record"
((${#absent[@]})) && printf 'A1: not here: %s\n' "${absent[@]}"
((${#missing[@]})) && printf 'A1: not read: %s\n' "${missing[@]}"
if ((unnamed)); then echo "A1: FAIL: the controls above have no name"; exit 1; fi
if ((${#missing[@]})) || [[ ! -s $record ]]; then echo "A1: INCONCLUSIVE: a surface was not read"; exit 2; fi
if [[ -n $partial ]]; then echo "A1: NO VERDICT: every control read has a name, but only a part of the surfaces was asked for"; exit 2; fi
echo "A1: PASS: every control read has a name. A listening with a screen reader is still needed (docs/testing/gates.md)."
