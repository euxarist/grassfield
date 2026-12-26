#!/usr/bin/env bash
# grassfield-ask (ADR-0094 D-3; docs/specs/ask-services.md) against stand-ins for systemd-run, systemctl, bubblewrap and Claude Code (ask_agent.d/): the
# question on standard input and nowhere else, the restricted form, the chosen environment, the box asked for, who is not asked, how an answer ends,
# Stop. No real agent and no real unit is ever started here: ask_agent_box.sh makes the box, ask_agent_real.sh runs the agent, without a network. Prints PASS/FAIL, exits non-zero on failure.
set -euo pipefail
root=$(git -C "$(dirname "$0")" rev-parse --show-toplevel)
tmp=$(mktemp -d "${GRASSFIELD_TEST_TMP:-${TMPDIR:-/tmp}}/ask-agent.XXXXXX")
trap 'rm -rf "$tmp"' EXIT
python3 -I "$root/tests/shell/ask_agent.d/check.py" "$root" "$tmp"
