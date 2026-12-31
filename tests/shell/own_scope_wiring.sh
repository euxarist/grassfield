#!/usr/bin/env bash
# What the shell starts and that can take much memory runs in a scope of its own, checked statically: a dev session starts nothing in the
# person's user manager, so the real start is never seen by a test. In the shell's unit that memory counts against its MemoryHigh, and the
# kernel then holds back the one thread that draws every surface (ADR-0006, amendment 2026-12-28; docs/specs/menubar.md, "Agent Usage").
# The scope itself (AppLaunch.helperScopeArgv, readerScopeArgv) is tests/unit/tst_applaunch.qml. Fails when one of these is reverted:
#  * the updater of Agent Usage, whose agents are other people's programs (#261);
#  * Search's two readers of the disk, by name and by what the files hold.
set -uo pipefail
root=${WIRING_ROOT:-$(git -C "$(dirname "$0")" rev-parse --show-toplevel)}
cd "$root" || exit 2
fail=0
check() { if "$@"; then echo "PASS: $desc"; else echo "FAIL: $desc"; fail=1; fi; }
# Every line of FILE that starts it (WHERE, a pattern) goes through SCOPE; and there is one.
scoped() {
  local starts
  starts=$(grep -E "$2" "$1") || return 1
  ! grep -qvE "$3" <<<"$starts"
}

desc="Agent Usage: the updater and the agents it asks run in a scope of their own"
check scoped shell/services/AgentUsage.qml 'command( =|:).*root\.updateProgram' 'command( =|:) Apps\.helperScoped\('

desc="Search: the walk through the whole home folder does too, and gives way to the apps"
check scoped shell/search/Search.qml 'searchProc\.createObject\(' 'command: whole \? Apps\.readerScoped\('

desc="Search: so does the search in what the files hold"
check scoped shell/search/Search.qml 'findProc\.createObject\(' 'command: Apps\.readerScoped\('
exit $fail
