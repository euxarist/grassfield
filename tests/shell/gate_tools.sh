#!/usr/bin/env bash
# GF-008 residual tools: scripts/gates/p4-search-latency.sh and scripts/gates/r1-restart.sh give honest verdicts. Fixtures only:
# a small file tree, journal excerpts and shell logs written here; the real journal and sessions are never read.
set -euo pipefail
root=$(git -C "$(dirname "$0")" rev-parse --show-toplevel)
tmp=$(mktemp -d "${GRASSFIELD_TEST_TMP:-${TMPDIR:-/tmp}}/gate-tools.XXXXXX")
trap 'rm -rf "$tmp"' EXIT
fail=0
check() { if "$@"; then echo "PASS: $desc"; else echo "FAIL: $desc"; fail=1; fi; }
p4=$root/scripts/gates/p4-search-latency.sh
r1=$root/scripts/gates/r1-restart.sh

# ---- P4 ----
if command -v plocate >/dev/null && command -v updatedb >/dev/null; then
  out=$(P4_FIXTURE_DIR=$tmp/fx bash "$p4" --files 1000 --runs 2 2>&1) && rc=0 || rc=$?
  desc="P4 on a fixture: the provider alone is PROXY (never PASS, exit 2), the fixture is removed afterwards"
  check bash -c 'grep -q "^P4 files: PROXY find-files on 1000 files" <<<"$1" && grep -q "excludes .*the shell" <<<"$1" && [[ $2 == 2 && ! -e "$3/fx" ]]' _ "$out" "$rc" "$tmp"
  out=$(P4_FIXTURE_DIR=$tmp/fx bash "$p4" --files 1000 --runs 1 --limit-ms 0 2>&1) && rc=0 || rc=$?
  desc="P4: a provider slower than the limit FAILS (a lower bound over the limit is conclusive)"
  check bash -c 'grep -q "^P4 files: FAIL" <<<"$1" && [[ $2 == 1 ]]' _ "$out" "$rc"
else
  echo "SKIP: plocate/updatedb not installed"
fi
line() { printf '  INFO qml: grassfield-shell: %s\n' "$@"; }
line 'search keystroke->results 12 ms, 3 results' 'search keystroke->results 31 ms, 3 results' >"$tmp/apps-ok.log"
line 'search keystroke->results 80 ms, 3 results' >"$tmp/apps-slow.log"
line 'search files via index 120 results, merge 40 ms' >"$tmp/merge.log"
line 'search keystroke->files 180 ms, 20 files via index' 'search keystroke->files 240 ms, 3 files via index' \
  'search keystroke->files 1900 ms, 1 files via the disk' 'search keystroke->files 900 ms, 2 files via contents' >"$tmp/files.log"
line 'search keystroke->files 180 ms, 20 files via index' 'search keystroke->files 410 ms, 3 files via index' 'search keystroke->files 420 ms, 3 files via index' >"$tmp/files-slow.log"
p4run() { out=$(bash "$p4" "$@" 2>&1) && rc=0 || rc=$?; }
says() { grep -q -- "$1" <<<"$out" && [[ $rc == "$2" ]]; } # <what the output holds> <exit code>
p4run --files 0 --shell-log-apps "$tmp/apps-ok.log"
desc="P4: app results from the shell's own timestamps within 50 ms: PASS"
check says "^P4 app results per keystroke: PASS" 0
p4run --files 0 --shell-log-apps "$tmp/apps-slow.log"
desc="P4: app results over 50 ms: FAIL, exit 1"
check says "^P4 app results per keystroke: FAIL" 1
p4run --files 0 --shell-log-files "$tmp/files.log"
desc="P4: files on the screen within 300 ms of the key: PASS, and what only the disk or the contents gave is told apart"
check says "^P4 files, key to screen: PASS n=2 median=180 p95=180 max=240 ms" 0
check says "found by the disk, not judged: n=1 median=1900" 0
check says "found by contents, not judged: n=1 median=900" 0
p4run --files 0 --shell-log-files "$tmp/files-slow.log"
desc="P4: files later than 300 ms: FAIL, exit 1"
check says "^P4 files, key to screen: FAIL n=3" 1
p4run --files 0 --shell-log-files "$tmp/merge.log"
desc="P4: a shell that logs only the merge of the files is NOT VERIFIED, exit 2"
check says "^P4 files, key to screen: NOT VERIFIED" 2
p4run --files 0 --shell-log-files "$tmp/files.log" --min 3
desc="P4: fewer searches than needed are NOT VERIFIED"
check says "^P4 files, key to screen: NOT VERIFIED (2 of the 3" 2
# The owner's session: the running version's searches, and no other's.
{
  line 'started, version 1.0.0-rc18, plugin protocol gfc/1 lock unlocked'
  for ((i = 0; i < 25; i++)); do line 'search keystroke->files 900 ms, 3 files via index' 'search keystroke->results 90 ms, 3 results'; done
  line 'started, version 1.0.0-rc19, plugin protocol gfc/1 lock unlocked'
  for ((i = 0; i < 12; i++)); do line 'search keystroke->files 210 ms, 3 files via index' 'search keystroke->results 9 ms, 3 results'; done
  line 'started, version 1.0.0-rc19, plugin protocol gfc/1 lock unlocked'
  for ((i = 0; i < 12; i++)); do line 'search keystroke->files 220 ms, 3 files via index' 'search keystroke->results 9 ms, 3 results'; done
} >"$tmp/journal"
P4_JOURNAL_FILE=$tmp/journal P4_HOME_FILES=250000 p4run --real
desc="P4 --real: the running version's searches over two starts, none of the earlier version's: PASS"
check says "^P4 files, key to screen: PASS n=24 .*max=220 ms" 0
check says "^P4: Grassfield 1.0.0-rc19, " 0
P4_JOURNAL_FILE=$tmp/journal P4_HOME_FILES=4000 p4run --real
desc="P4 --real: a home folder of fewer than 100,000 files has no verdict, exit 2"
check says "^P4 files, key to screen: NO VERDICT n=24" 2
P4_JOURNAL_FILE=$tmp/journal P4_HOME_FILES=4000 p4run --real --limit-ms 215
desc="P4 --real: too slow on few files is still a FAIL"
check says "^P4 files, key to screen: FAIL" 1
head -n 60 "$tmp/journal" >"$tmp/journal-few"
P4_JOURNAL_FILE=$tmp/journal-few P4_HOME_FILES=250000 p4run --real
desc="P4 --real: fewer than 20 searches are NOT VERIFIED, and it says what to do"
check says "Open Search, type the start of a file's name" 2
P4_JOURNAL_FILE=/dev/null p4run --real
desc="P4 --real: no shell in the journal is NOT VERIFIED"
check says "^P4 all: NOT VERIFIED (no start of the shell" 2
out=$(bash "$p4" --files 0 2>&1) && rc=0 || rc=$?
desc="P4: nothing to measure is NOT VERIFIED"
check grep -q "^P4 all: NOT VERIFIED" <<<"$out"
out=$(bash "$p4" --files 0 --shell-log-apps "$tmp/missing.log" 2>&1) && rc=0 || rc=$?
desc="P4: an unreadable log is NOT VERIFIED"
check grep -q "NOT VERIFIED (log .* not readable)" <<<"$out"

# ---- R1 ----
j() { printf '%s systemd[1]: %s\n' "$1" "$2"; }
q() { printf '%s qs[9]:   INFO qml: grassfield-shell: started, plugin protocol gfc/1 lock %s\n' "$1" "$2"; }
{
  j 2026-10-23T10:00:00.000000+02:00 "Started Grassfield shell (menu bar, Dock, notifications, lock, polkit agent)."
  q 2026-10-23T10:00:01.000000+02:00 unlocked
  j 2026-10-23T11:00:00.000000+02:00 "grassfield-shell.service: Main process exited, code=killed, status=11/SEGV"
  j 2026-10-23T11:00:01.000000+02:00 "grassfield-shell.service: Scheduled restart job, restart counter is at 1."
  j 2026-10-23T11:00:01.200000+02:00 "Started Grassfield shell (menu bar, Dock, notifications, lock, polkit agent)."
  q 2026-10-23T11:00:02.100000+02:00 unlocked
} >"$tmp/j-pass.txt"
sed 's/11:00:02.100000/11:00:08.100000/' "$tmp/j-pass.txt" >"$tmp/j-slow.txt"
sed 's/lock unlocked$/lock locked/; 1,2!b' "$tmp/j-pass.txt" >/dev/null
{
  j 2026-10-23T10:00:00.000000+02:00 "Started Grassfield shell (menu bar, Dock, notifications, lock, polkit agent)."
  q 2026-10-23T10:00:01.000000+02:00 locked
  j 2026-10-23T11:00:00.000000+02:00 "grassfield-shell.service: Main process exited, code=killed, status=11/SEGV"
  j 2026-10-23T11:00:01.000000+02:00 "grassfield-shell.service: Scheduled restart job, restart counter is at 1."
  q 2026-10-23T11:00:02.100000+02:00 unlocked
} >"$tmp/j-lockchange.txt"
{
  j 2026-10-23T10:00:00.000000+02:00 "Started Grassfield shell (menu bar, Dock, notifications, lock, polkit agent)."
  q 2026-10-23T10:00:01.000000+02:00 unlocked
  j 2026-10-23T12:00:00.000000+02:00 "grassfield-shell.service: Main process exited, code=exited, status=255/EXCEPTION"
  j 2026-10-23T12:00:00.100000+02:00 "Stopped Grassfield shell (menu bar, Dock, notifications, lock, polkit agent)."
  j 2026-10-23T12:00:20.000000+02:00 "Started Grassfield shell (menu bar, Dock, notifications, lock, polkit agent)."
  q 2026-10-23T12:00:21.000000+02:00 unlocked
} >"$tmp/j-logout.txt"
r1run() { R1_JOURNAL_FILE=$1 bash "$r1" --journal 2>&1; }
out=$(r1run "$tmp/j-pass.txt") && rc=0 || rc=$?
desc="R1: a restart in 2.1 s with the lock state kept: PASS"
check bash -c 'grep -q "^R1 journal: PASS (1 restart(s), worst 2100 ms" <<<"$1" && [[ $2 == 0 ]]' _ "$out" "$rc"
out=$(r1run "$tmp/j-slow.txt") && rc=0 || rc=$?
desc="R1: a restart in 8.1 s: FAIL, exit 1"
check bash -c 'grep -q "^R1 journal: FAIL (1 restart(s), worst 8100 ms" <<<"$1" && [[ $2 == 1 ]]' _ "$out" "$rc"
out=$(r1run "$tmp/j-lockchange.txt") && rc=0 || rc=$?
desc="R1: a restart that lost the lock state (locked before, unlocked after): FAIL"
check bash -c 'grep -q "^R1 journal: FAIL (.*lock state differed" <<<"$1" && [[ $2 == 1 ]]' _ "$out" "$rc"
out=$(r1run "$tmp/j-logout.txt") && rc=0 || rc=$?
desc="R1: a logout and a later login is not a restart: NOT VERIFIED (no restart of the unit)"
check bash -c 'grep -q "^R1 journal: NOT VERIFIED (no restart" <<<"$1" && [[ $2 == 0 ]]' _ "$out" "$rc"
exit "$fail"
