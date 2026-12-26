#!/usr/bin/env bash
# What the person's own Claude Code really sends when grassfield-ask runs it (ADR-0094 D-3; docs/specs/ask-services.md), against a stand-in for its
# service: one request with the question and no tool, nothing of the person's, and no text that is a command or a file. To be run at each new version
# of the agent: an update can change its options.
# IN A NETWORK OF ITS OWN, without a way out, and with a dummy key: an agent can find a real account and ask a real service. Where no such network can
# be made, or without the agent (GRASSFIELD_TEST_CLAUDE, else `claude` on PATH), it is SKIPPED. Prints PASS/FAIL, exits non-zero on failure.
set -euo pipefail
root=$(git -C "$(dirname "$0")" rev-parse --show-toplevel)
if [[ ${1:-} != inside ]]; then
  program=$(command -v "${GRASSFIELD_TEST_CLAUDE:-claude}" || true)
  [[ -n $program ]] || { echo "SKIP: ask_agent_real: the agent is not installed"; exit 0; }
  box=$(command -v "${GRASSFIELD_TEST_BWRAP:-bwrap}" || true)
  [[ -n $box ]] || { echo "SKIP: ask_agent_real: bubblewrap is not installed"; exit 0; }
  unshare --user --map-current-user --net true 2>/dev/null || { echo "SKIP: ask_agent_real: no network of its own can be made here"; exit 0; }
  exec unshare --user --map-current-user --net --keep-caps bash "$0" inside "$(realpath "$program")" "$box"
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
python3 -I "$root/tests/shell/ask_agent.d/anthropic.py" "$tmp/log" >"$tmp/ready" &
server=$!
for _ in {1..100}; do [[ -s $tmp/ready ]] && break; sleep 0.05; done
python3 -I "$root/tests/shell/ask_agent.d/real.py" "$root" "$tmp" "$2" "$3"
