#!/usr/bin/env bash
# The box grassfield-ask runs an agent in (ADR-0094 D-3; docs/specs/ask-services.md section 3), made by the real bubblewrap: a program in the place of
# the agent looks for the person's files, writes where it can and renews its account. No agent and no service. SKIPPED where no box can be made (no
# bubblewrap, GRASSFIELD_TEST_BWRAP names another, or no user namespaces). Prints PASS/FAIL, exits non-zero on failure.
set -euo pipefail
root=$(git -C "$(dirname "$0")" rev-parse --show-toplevel)
box=$(command -v "${GRASSFIELD_TEST_BWRAP:-bwrap}" || true)
if [[ -z $box ]] || ! "$box" --unshare-all --ro-bind /usr /usr --symlink usr/lib /lib --symlink usr/lib64 /lib64 --proc /proc --dev /dev /usr/bin/true 2>/dev/null; then
  echo "SKIP: ask_agent_box: no box can be made here"
  exit 0
fi
tmp=$(mktemp -d "${GRASSFIELD_TEST_TMP:-${TMPDIR:-/tmp}}/ask-box.XXXXXX")
trap 'rm -rf "$tmp"' EXIT
python3 -I "$root/tests/shell/ask_agent.d/box.py" "$root" "$tmp" "$box"
