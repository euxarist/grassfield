#!/usr/bin/env bash
# Runs the scenarios that need a nested session (the `nested` and `visual` layers of tests/inventory.json, bare commands until now:
# nobody saw which of them no longer checked anything), one after the other, and says for each what it is worth:
#   passed        exit 0 and at least one check that passed
#   not checked   exit 0 and not one check (a SKIP is not a pass)
#   not run       exit 2: the scenario refused its environment (no battery, no plugin, a tool that is missing)
#   failed        any other exit, or the time limit
# A fresh nested session (scripts/dev/nested-down.sh, nested-up.sh) is started for the first one, after a failure, when the session
# no longer answers unlocked, and for the scenarios that ask for another kind of session.
#
#   scripts/dev/scenarios.sh [--layer nested|visual|all] [--limit SECONDS] [--logs DIR] [--slow FACTOR] [REGEX...]
#     --layer   default nested; REGEX: only the paths that match one of them
#     --limit   for one scenario, default 900
#     --logs    where each log goes (<name>.log, results.tsv), default .dev/scenarios/<timestamp>
#     --slow    the scenarios' own waits (sleep, timeout) last FACTOR times longer: a computer without a graphics card
# A bare command, in a graphical session, never the one being used for work (the scenarios move a pointer and a keyboard of their own in
# the nested session only, and draw for hours). Exit: 0 every scenario passed, 1 one failed, 2 usage; the ones not checked or not run are
# listed at the end and make the exit 3: they are not a pass.
set -uo pipefail
root=$(git -C "$(dirname "$0")" rev-parse --show-toplevel)
cd "$root" || exit 2
layer=nested limit=900 logs="" slow="" want=()
while (($#)); do
  case $1 in
    --layer) layer=${2:?}; shift ;;
    --limit) limit=${2:?}; shift ;;
    --logs) logs=${2:?}; shift ;;
    --slow) slow=${2:?}; shift ;;
    -h | --help) sed -n '2,/^set -uo/p' "$0" | sed '$d;s/^# \{0,1\}//'; exit 0 ;;
    -*) echo "scenarios: unknown option $1 (--help)" >&2; exit 2 ;;
    *) want+=("$1") ;;
  esac
  shift
done
[[ $layer =~ ^(nested|visual|all)$ && $limit =~ ^[1-9][0-9]*$ && ${slow:-1} =~ ^[0-9]+(\.[0-9]+)?$ ]] || { echo "scenarios: bad option (--help)" >&2; exit 2; }
logs=${logs:-$root/.dev/scenarios/$(date +%Y%m%d-%H%M%S)}
mkdir -p "$logs"
mapfile -t list < <(python3 -I - "$root/tests/inventory.json" "$layer" "${want[@]}" <<'P'
import json, re, sys
layers = {"nested", "visual"} if sys.argv[2] == "all" else {sys.argv[2]}
for t in json.load(open(sys.argv[1], encoding="utf-8"))["tests"]:
    if t["layer"] in layers and (not sys.argv[3:] or any(re.search(r, t["path"]) for r in sys.argv[3:])):
        print(t["path"])
P
)
((${#list[@]})) || { echo "scenarios: no scenario matches" >&2; exit 2; }

# The same commands, their time multiplied (--slow): first in the PATH of the scenarios only.
if [[ -n $slow ]]; then
  bin=$logs/bin
  mkdir -p "$bin"
  cat >"$bin/sleep" <<'S'
#!/usr/bin/env bash
a=(); for x in "$@"; do if [[ $x =~ ^[0-9]*\.?[0-9]+$ ]]; then a+=("$(awk -v x="$x" -v f="$SLOW_FACTOR" 'BEGIN { print x * f }')"); else a+=("$x"); fi; done
exec /usr/bin/sleep "${a[@]}"
S
  cat >"$bin/timeout" <<'S'
#!/usr/bin/env bash
a=()
while (($#)); do
  case $1 in
    -k | -s) a+=("$1" "$2"); shift ;;
    -*) a+=("$1") ;;
    *) [[ $1 =~ ^[0-9]*\.?[0-9]+$ ]] && a+=("$(awk -v x="$1" -v f="$SLOW_FACTOR" 'BEGIN { print x * f }')") || a+=("$1"); shift; a+=("$@"); break ;;
  esac
  shift
done
exec /usr/bin/timeout "${a[@]}"
S
  chmod 755 "$bin/sleep" "$bin/timeout"
fi

# What a scenario asks of nested-up.sh (their usage lines).
session_of() { case $1 in */minimize_fallback.sh | */abi_mismatch.sh) echo --no-plugin ;; esac; }
# Unlocked, the plugin there, and no window left by the scenario before (several refuse to start beside another's window).
answers() { [[ $(timeout 20 scripts/nestctl -j clients 2>/dev/null | jq length 2>/dev/null) == 0 && $(timeout 20 tests/visual/ipc.sh lock status 2>/dev/null) == unlocked && $(timeout 20 tests/visual/ipc.sh capabilities status 2>/dev/null) == ready* ]]; }
fresh_session() { # <options>
  local n
  timeout 60 scripts/dev/nested-down.sh >"$logs/session.log" 2>&1
  # shellcheck disable=SC2086 # the options, or none
  timeout 300 scripts/dev/nested-up.sh $1 >>"$logs/session.log" 2>&1 || return 1
  for n in $(seq 1 90); do answers && return 0; sleep 1; done
  return 1
}

passed=0 failed=0 empty=() notrun=() failures=()
last=none dirty=1
for t in "${list[@]}"; do
  name=${t##*/} name=${name%.*}
  [[ $t == tests/visual/scenarios/* ]] && name=scenario-$name
  kind=$(session_of "$t")
  if ((dirty)) || [[ $kind != "$last" ]] || ! answers; then
    fresh_session "$kind" || echo "scenarios: the nested session did not answer within 90 s ($logs/session.log)" >&2
    last=$kind
  fi
  start=$SECONDS
  if [[ -n $slow ]]; then
    SLOW_FACTOR=$slow PATH=$logs/bin:$PATH /usr/bin/timeout -k 10 "$limit" "$t" >"$logs/$name.log" 2>&1 </dev/null
  else
    timeout -k 10 "$limit" "$t" >"$logs/$name.log" 2>&1 </dev/null
  fi
  rc=$?
  good=$(grep -acE '(^|[^A-Z])PASS([^A-Z]|$)|: OK( |$)|^ok ' "$logs/$name.log")
  bad=$(grep -acE '(^|[^A-Z])FAIL([^A-Z]|$)|^not ok' "$logs/$name.log")
  dirty=0
  if ((rc == 0 && good > 0)); then verdict=passed passed=$((passed + 1))
  elif ((rc == 0)); then verdict="not checked" empty+=("$t")
  elif ((rc == 2)); then verdict="not run" notrun+=("$t") dirty=1
  else verdict=failed failures+=("$t") failed=$((failed + 1)) dirty=1; fi
  printf '%s\t%s\t%s\texit %s\t%s passed, %s failed\t%ss\n' "$(date +%T)" "$verdict" "$t" "$rc" "$good" "$bad" $((SECONDS - start)) | tee -a "$logs/results.tsv"
done
timeout 60 scripts/dev/nested-down.sh >>"$logs/session.log" 2>&1

echo "scenarios: ${#list[@]} run: $passed passed, $failed failed, ${#empty[@]} not checked, ${#notrun[@]} not run ($logs)"
for t in "${failures[@]}"; do echo "  failed: $t"; done
for t in "${empty[@]}"; do echo "  not checked: $t"; done
for t in "${notrun[@]}"; do echo "  not run: $t"; done
((failed)) && exit 1
((${#empty[@]} + ${#notrun[@]})) && exit 3
exit 0
