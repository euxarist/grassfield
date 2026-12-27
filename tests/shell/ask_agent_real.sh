#!/usr/bin/env bash
# What the person's own Claude Code and Codex really send when grassfield-ask runs them (ADR-0094 D-3; docs/specs/ask-services.md), against stand-ins for their
# services: a request with the question, nothing of the person's, no text that is a command or a file, and no tool that does anything. To be run at each new
# version of an agent: an update can change its options.
# IN A NETWORK OF ITS OWN, without a way out, and with a dummy key: an agent can find a real account and ask a real service. Where no such network can
# be made, or without an agent (GRASSFIELD_TEST_CLAUDE, GRASSFIELD_TEST_CODEX, else `claude` and `codex` on PATH), it is SKIPPED. Prints PASS/FAIL, exits
# non-zero on failure.
set -euo pipefail
root=$(git -C "$(dirname "$0")" rev-parse --show-toplevel)
if [[ ${1:-} != inside ]]; then
  box=$(command -v "${GRASSFIELD_TEST_BWRAP:-bwrap}" || true)
  [[ -n $box ]] || { echo "SKIP: ask_agent_real: bubblewrap is not installed"; exit 0; }
  unshare --user --map-current-user --net true 2>/dev/null || { echo "SKIP: ask_agent_real: no network of its own can be made here"; exit 0; }
  fail=0
  for agent in claude codex; do
    named=GRASSFIELD_TEST_${agent^^}
    program=$(command -v "${!named:-$agent}" || true)
    [[ -n $program ]] || { echo "SKIP: ask_agent_real: $agent is not installed"; continue; }
    unshare --user --map-current-user --net --keep-caps bash "$0" inside "$agent" "$(realpath "$program")" "$box" || fail=1
  done
  exit $fail
fi
# Nothing leaves from here on.
if [[ -n $(ip -o route 2>/dev/null || true) ]] || python3 -c 'import socket; socket.create_connection(("1.1.1.1", 443), 2)' 2>/dev/null; then
  echo "FAIL: ask_agent_real: there is a way out of this network"
  exit 1
fi
tmp=$(mktemp -d "${GRASSFIELD_TEST_TMP:-${TMPDIR:-/tmp}}/ask-real.XXXXXX")
server=""
cleanup() {
  [[ -z $server ]] || kill "$server" 2>/dev/null || true
  rm -rf "$tmp"
}
trap cleanup EXIT
: >"$tmp/log"
declare -A service=([claude]=anthropic [codex]=openai)
python3 -I "$root/tests/shell/ask_agent.d/${service[$2]}.py" "$tmp/log" >"$tmp/ready" &
server=$!
for _ in {1..100}; do [[ -s $tmp/ready ]] && break; sleep 0.05; done
python3 -I "$root/tests/shell/ask_agent.d/real.py" "$root" "$tmp" "$2" "$3" "$4"
