#!/usr/bin/env bash
# ADR-0041 step 6a (owner decision SQ-5 A) as amended on 2026-12-01 (stability audit of 2026-11-30, 4.4 and G2):
# packaging/bin/grassfield-shell-watchdog, the one long-lived liveness probe of the shell and of the security process, against
# fakes: the beat files are written by the test, `systemctl` reports the units' states from files and logs every call,
# `busctl` logs the notices, a session-gone stand-in answers what the case wants. The probe runs from a scratch copy with a
# PATH that holds the fakes only, a look every 0.05 s (GRASSFIELD_WATCHDOG_PERIOD) and a bounded number of looks
# (GRASSFIELD_WATCHDOG_LOOKS): no session, no systemd, nothing real is asked or killed.
#   - steady state (looks of 0.2 s there, so that a beater the loaded test machine stalls a moment is not a stopped beat): two
#     processes that beat cost nothing: no command at all is started (any command but the fakes would be
#     "not found" on that PATH), not even `sleep`;
#   - a beat that stops: the main process is killed with SIGKILL at the 8th look without a beat (STALE_MAX), not before; on a
#     loaded machine at the 12th; only an active/running unit whose MainPID wrote the beat; a new process before its first
#     beat, a stopped unit, a session that ends: nothing killed;
#   - the security process: killed the same way, with a notice; at its start limit (failed) a notice, then its failed state
#     reset and a start after 3 looks, the next after 6 (the delay doubles); a beat again withdraws the notice;
#   - the shell's unit is never started, reset or stopped; nothing ever unlocks.
# The stability audit of 2026-12-30:
#   - ST-L04: a process that never beat is killed once its unit is 60 s old (120 s loaded), by systemd's
#     ActiveEnterTimestampMonotonic against a monotonic "now" (a python3 stand-in here); younger, or of unknown age, never;
#   - ST-C02: with a runtime folder nobody can write to, a missing beat kills nothing: one "no room" notice, withdrawn when
#     the beats come back; a process still silent once there is room again is killed;
#   - ST-L11: the session's instance is read again from the user manager's environment when the security beat is missing;
#     a manager without GRASSFIELD_SESSION=1 ends the probe;
#   - ST-L02: with no notification server the compositor shows the notice (`hyprctl notify`), with the key that logs out;
#     neither process in a young session leaves the mark grassfield-login reads.
# The beats' writers are live processes of the test (two `sleep`): the probe asks systemd early about a beat whose writer is
# no longer a process, so a made-up process id would be asked about at the 3rd look.
set -euo pipefail
root=$(git -C "$(dirname "$0")" rev-parse --show-toplevel)
tmp=$(mktemp -d "${GRASSFIELD_TEST_TMP:-${TMPDIR:-/tmp}}/shell-watchdog.XXXXXX")
sleep 900 &
shell_pid=$!
sleep 900 &
sec_pid=$!
trap 'kill "$shell_pid" "$sec_pid" 2>/dev/null; chmod -R u+rwx "$tmp" 2>/dev/null; rm -rf "$tmp"' EXIT
fail=0
check() { if "$@"; then echo "PASS: $desc"; else echo "FAIL: $desc"; fail=1; fi; }
mkdir -p "$tmp/bin" "$tmp/lib" "$tmp/run"
cp "$root/packaging/bin/grassfield-shell-watchdog" "$tmp/lib/grassfield-shell-watchdog"
cat >"$tmp/lib/session-gone" <<'SH'
#!/bin/sh
echo "session-gone" >>"$FAKE_LOG"
[ "${FAKE_GONE:-0}" = 1 ] && exit 0
exit 1
SH
# The fakes use the shell's builtins only: nothing else is on the probe's PATH. The units' states: $FAKE_DIR/<unit> holds "ActiveState SubState MainPID"; $FAKE_DIR/<unit>.entered its
# ActiveEnterTimestampMonotonic (microseconds; no file: systemd answers nothing); $FAKE_DIR/environment the user manager's
# environment (no file: no answer). $FAKE_DIR/now is the monotonic clock python3 reads (microseconds).
cat >"$tmp/bin/systemctl" <<'SH'
#!/bin/sh
echo "systemctl $*" >>"$FAKE_LOG"
for unit; do :; done
case "$*" in
  "--user show -p ActiveState -p SubState -p MainPID "*)
    read -r a s p <"$FAKE_DIR/$unit"
    printf 'ActiveState=%s\nSubState=%s\nMainPID=%s\n' "$a" "$s" "$p"
    ;;
  "--user show -p ActiveEnterTimestampMonotonic --value "*)
    if [ -f "$FAKE_DIR/$unit.entered" ]; then read -r v <"$FAKE_DIR/$unit.entered"; echo "$v"; fi
    ;;
  "--user show-environment")
    if [ -f "$FAKE_DIR/environment" ]; then while read -r v; do echo "$v"; done <"$FAKE_DIR/environment"; fi
    ;;
  # The killed process's unit restarts at once under another MainPID (Restart=always), its start time now; FAKE_NEXT_AGE
  # seconds ago instead, for a replacement that is that old when it is next asked about.
  "--user kill --kill-whom=main --signal=SIGKILL grassfield-shell.service")
    echo "active running 5678" >"$FAKE_DIR/grassfield-shell.service"
    if [ -f "$FAKE_DIR/now" ]; then read -r v <"$FAKE_DIR/now"; echo "$((v - ${FAKE_NEXT_AGE:-0} * 1000000))" >"$FAKE_DIR/grassfield-shell.service.entered"; fi
    ;;
  "--user kill --kill-whom=main --signal=SIGKILL grassfield-security.service")
    echo "active running 6789" >"$FAKE_DIR/grassfield-security.service"
    if [ -f "$FAKE_DIR/now" ]; then read -r v <"$FAKE_DIR/now"; echo "$v" >"$FAKE_DIR/grassfield-security.service.entered"; fi
    ;;
esac
exit 0
SH
# FAKE_NO_SERVER=1: no notification server answers (the shell, which owns it, is down).
cat >"$tmp/bin/busctl" <<'SH'
#!/bin/sh
echo "busctl $*" >>"$FAKE_LOG"
[ "${FAKE_NO_SERVER:-0}" = 1 ] && exit 1
case "$*" in *" Notify "*) echo "u 42" ;; esac
exit 0
SH
cat >"$tmp/bin/python3" <<'SH'
#!/bin/sh
if [ -f "$FAKE_DIR/now" ]; then read -r v <"$FAKE_DIR/now"; echo "$v"; else exit 1; fi
SH
# `timeout -k 1 5 COMMAND...`: the command, unbounded.
cat >"$tmp/bin/timeout" <<'SH'
#!/bin/sh
shift 3
exec "$@"
SH
cat >"$tmp/bin/hyprctl" <<'SH'
#!/bin/sh
echo "hyprctl[${HYPRLAND_INSTANCE_SIGNATURE:-}] $*" >>"$FAKE_LOG"
exit 0
SH
cat >"$tmp/bin/rm" <<'SH'
#!/bin/sh
exec /usr/bin/rm "$@"
SH
chmod +x "$tmp/lib/grassfield-shell-watchdog" "$tmp/lib/session-gone" "$tmp"/bin/*
bash_bin=$(command -v bash)
ui_beat=$tmp/run/grassfield-shell-beat
sec_beat=$tmp/run/grassfield-lock-state-test-sig
unit() { mkdir -p "$tmp/units"; echo "$2 $3 $4" >"$tmp/units/$1"; }
pressure() { # <cpu some avg10> <memory some avg10>, in /proc/pressure's format
  mkdir -p "$tmp/pressure"
  printf 'some avg10=%s avg60=0.00 avg300=0.00 total=1\nfull avg10=0.00 avg60=0.00 avg300=0.00 total=0\n' "$1" >"$tmp/pressure/cpu"
  printf 'some avg10=%s avg60=0.00 avg300=0.00 total=1\nfull avg10=0.00 avg60=0.00 avg300=0.00 total=0\n' "$2" >"$tmp/pressure/memory"
}
sec_state() { printf '{"v":1,"state":"%s","seq":%s,"writer":%s,"displaysOff":false,"motion":{},"authorizing":false,"securityKeyboard":false}\n' "$1" "$2" "$3"; }
fresh() {
  rm -rf "$tmp/run" "$tmp/log" "$tmp/err" "$tmp/units" "$tmp/beating" "$tmp/stat"
  mkdir -p -m 700 "$tmp/run"; : >"$tmp/log"
  unit grassfield-shell.service active running "$shell_pid"
  unit grassfield-security.service active running "$sec_pid"
  echo "$shell_pid 1" >"$ui_beat"
  sec_state unlocked 1 "$sec_pid" >"$sec_beat"
  pressure 0.00 0.00
}
beater_pid=""
beat_on() { # <ui|security|both> [security writer]: that process beats, its file changing every 0.02 s, until beat_off
  local who=$1 writer=${2:-$sec_pid}
  : >"$tmp/beating"
  (n=1; while [ -e "$tmp/beating" ]; do n=$((n + 1))
    if [ "$who" != security ]; then echo "$shell_pid $n" >"$ui_beat.new" && mv -f "$ui_beat.new" "$ui_beat"; fi
    if [ "$who" != ui ]; then sec_state unlocked "$n" "$writer" >"$sec_beat.new" && mv -f "$sec_beat.new" "$sec_beat"; fi
    sleep 0.02; done) &
  beater_pid=$!
}
beat_off() { rm -f "$tmp/beating"; [ -z "$beater_pid" ] || wait "$beater_pid" 2>/dev/null || true; beater_pid=""; }
run() { # <looks> [VAR=value...]: the probe for that many looks; its exit code in $rc
  local looks=$1
  shift
  rc=0
  env -i PATH="$tmp/bin" XDG_RUNTIME_DIR="$tmp/run" HYPRLAND_INSTANCE_SIGNATURE=test-sig FAKE_LOG="$tmp/log" FAKE_DIR="$tmp/units" \
    GRASSFIELD_WATCHDOG_PERIOD=0.05 GRASSFIELD_WATCHDOG_LOOKS="$looks" GRASSFIELD_SHELL_WATCHDOG_PRESSURE="$tmp/pressure" \
    GRASSFIELD_SHELL_WATCHDOG_STAT="$tmp/stat" "$@" \
    "$bash_bin" "$tmp/lib/grassfield-shell-watchdog" 2>>"$tmp/err" || rc=$?
  return 0
}
kill_line() { echo "systemctl --user kill --kill-whom=main --signal=SIGKILL $1"; }
kills() { grep -c -x -- "$(kill_line "$1")" "$tmp/log" 2>/dev/null || true; }
calls() { grep -c "" "$tmp/log" 2>/dev/null || true; }
notices() { grep -c " Notify " "$tmp/log" 2>/dev/null || true; }

# 1. The steady state: both beat, nothing is started.
fresh; beat_on both; run 40 GRASSFIELD_WATCHDOG_PERIOD=0.2; beat_off
desc="4.4: two processes that beat cost nothing: 40 looks start no command (not even sleep: none is on its PATH), kill nothing, exit 0"
check test "$rc" = 0 -a "$(calls)" = 0 -a ! -s "$tmp/err"

# 2. The shell stops beating. Looks 0.2 s apart where nothing else may be asked: a loaded runner that holds the other beat back for 0.15 s would make it a second dead process.
fresh; beat_on security; run 7 GRASSFIELD_WATCHDOG_PERIOD=0.2; beat_off
desc="a shell whose beat stopped is not judged before its 8th look without a beat: nothing asked, nothing killed"
check test "$(calls)" = 0 -a "$(kills grassfield-shell.service)" = 0
fresh; beat_on security; run 9 GRASSFIELD_WATCHDOG_PERIOD=0.2; beat_off
desc="at the 8th look without a beat (80 s in the session) the shell's main process is killed with SIGKILL through the user manager, once"
check test "$(kills grassfield-shell.service)" = 1
desc="the kill is logged with what the diagnostic report looks for (\"did not answer\", SIGKILL)"
check grep -q "^grassfield-shell-watchdog: the shell (pid $shell_pid) did not answer: no beat for .*: SIGKILL" "$tmp/err"
desc="for the shell it asks the unit's state, asks session-gone and kills, nothing else (no start, stop, restart or reset of its unit, no notice)"
check test "$(grep -v -x -e "$(kill_line grassfield-shell.service)" -e "systemctl --user show -p ActiveState -p SubState -p MainPID grassfield-shell.service" -e session-gone "$tmp/log" | grep -c "")" = 0
fresh; beat_on security; run 17; beat_off
desc="the restarted shell's own clock: no second kill 8 looks later while the unit's MainPID is not the beat's writer (the old line stays, written by the dead process)"
check test "$(kills grassfield-shell.service)" = 1
fresh; pressure 55.37 0.00; beat_on security; run 11; beat_off
desc="on a loaded machine (cpu some avg10 55 %) the 8th look kills nothing: the bound is 12 looks (120 s)"
check test "$(kills grassfield-shell.service)" = 0
fresh; pressure 0.00 12.50; beat_on security; run 13; beat_off
desc="a hang while memory some avg10 is 12 % is still killed, at the 12th look: extended, never skipped"
check test "$(kills grassfield-shell.service)" = 1
for st in "activating start 0" "failed failed 0" "inactive dead 0" "active running 5555" "active exited $shell_pid"; do
  fresh
  # shellcheck disable=SC2086
  unit grassfield-shell.service $st; beat_on security; run 20; beat_off
  desc="a shell unit that does not run the beat's writer ($st): nothing killed, its unit never started or reset"
  check test "$(kills grassfield-shell.service)" = 0 -a "$(grep -c -E "systemctl --user (start|restart|reset-failed|stop)" "$tmp/log" || true)" = 0
done
fresh; rm -f "$ui_beat"; beat_on security; run 20; beat_off
desc="a shell that never wrote a beat and whose start time systemd does not give: never killed"
check test "$(kills grassfield-shell.service)" = 0
fresh; beat_on security; run 9 FAKE_GONE=1; beat_off
desc="once the compositor is gone (the session ends): nothing killed, the probe ends"
check test "$rc" = 0 -a "$(kills grassfield-shell.service)" = 0 -a "$(grep -c session-gone "$tmp/log")" -ge 1
fresh; ln -sf "$tmp/elsewhere" "$ui_beat"; echo "$shell_pid 9" >"$tmp/elsewhere"; beat_on security; run 20; beat_off
desc="a link at the beat's path is never read: no writer, never judged"
check test "$(kills grassfield-shell.service)" = 0
fresh; beat_on both; run 20 XDG_RUNTIME_DIR=; beat_off
desc="without XDG_RUNTIME_DIR nothing is watched: exit 0 at once, nothing asked"
check test "$rc" = 0 -a "$(calls)" = 0

# 3. The security process (audit G2): a hang, then its start limit.
fresh; sec_state locked 7 "$sec_pid" >"$sec_beat"; beat_on ui; run 10; beat_off
desc="G2: a security process whose beat stopped (the lock state's seq) is killed with SIGKILL at its 8th look, once; the shell that beats is not"
check test "$(kills grassfield-security.service)" = 1 -a "$(kills grassfield-shell.service)" = 0
desc="G2: the user is told (one notice, in English by default)"
check bash -c '[[ $(grep -c " Notify " "$1") == 1 ]] && grep -q " Notify susssasa{sv}i Grassfield 0  The lock screen and password prompts were restarted They had stopped responding" "$1"' _ "$tmp/log"
fresh; sec_state locked 7 "$sec_pid" >"$sec_beat"; beat_on ui; run 10 GRASSFIELD_LANG=fr; beat_off
desc="G2: the notice in French under GRASSFIELD_LANG=fr"
check grep -q " Notify .* L’écran de verrouillage et les demandes de mot de passe ont redémarré Ils ne répondaient plus" "$tmp/log"
fresh; unit grassfield-security.service failed failed 0; beat_on ui; run 4; beat_off
desc="G2: a security unit at its start limit (failed) is found at the 3rd look without a beat, the user told, nothing started yet"
check bash -c '[[ $(grep -c " Notify " "$1") == 1 ]] && grep -q "The lock screen and password prompts are not running They stopped several times in a row. Grassfield starts them again in 0 s" "$1" && ! grep -q "reset-failed\|--user start" "$1"' _ "$tmp/log"
fresh; unit grassfield-security.service failed failed 0; beat_on ui; run 7; beat_off
desc="G2: 3 looks later its failed state and start limit are reset and it is started again, without waiting for the start"
check bash -c 'grep -qx "systemctl --user reset-failed grassfield-security.service" "$1" && grep -qx "systemctl --user start --no-block grassfield-security.service" "$1" && [[ $(grep -c "reset-failed" "$1") == 1 ]]' _ "$tmp/log"
fresh; unit grassfield-security.service failed failed 0; beat_on ui; run 32; beat_off
desc="G2: still failed: each next start comes after a delay twice as long (the first look reads the beat, the 4th finds it failed: starts at looks 7, 16 and 31, 3, 6 and 12 looks after each notice)"
check bash -c '[[ $(grep -c "^systemctl --user start --no-block grassfield-security.service$" "$1") == 3 && $(grep -c " Notify " "$1") == 3 ]]' _ "$tmp/log"
desc="G2: the shell's unit is never started or reset (its stop is the loop detector's: safe mode)"
check test "$(grep -c -E "systemctl --user (start|reset-failed|restart).*grassfield-shell" "$tmp/log" || true)" = 0
fresh; unit grassfield-security.service active running 3333; beat_on both 3333; run 12 GRASSFIELD_WATCHDOG_PERIOD=0.2; beat_off
desc="G2: a security process that beats (the restarted one, another pid) is never asked about nor killed, and nothing is withdrawn"
check test "$(calls)" = 0
# Failed, then started again by the probe (the fake unit comes back at look 6): its beats withdraw the notice.
fresh; unit grassfield-security.service failed failed 0; beat_on ui
(for _ in $(seq 1 200); do grep -q "^systemctl --user start --no-block grassfield-security.service$" "$tmp/log" && break; sleep 0.02; done
  unit grassfield-security.service active running 3333; n=10
  for _ in $(seq 1 40); do n=$((n + 1)); sec_state unlocked "$n" 3333 >"$sec_beat.new" && mv -f "$sec_beat.new" "$sec_beat"; sleep 0.02; done) &
bp=$!
run 20; beat_off; wait "$bp" 2>/dev/null || true
desc="G2: the notice posted for a failed unit is withdrawn once the security process beats again"
check bash -c 'grep -q " Notify " "$1" && grep -qx "busctl --user --auto-start=no --timeout=5 call org.freedesktop.Notifications /org/freedesktop/Notifications org.freedesktop.Notifications CloseNotification u 42" "$1"' _ "$tmp/log"

# 4. ST-L04: a process that never beat. The clock reads 1000 s; a unit's start is given as its age.
age() { mkdir -p "$tmp/units"; echo 1000000000 >"$tmp/units/now"; echo $(((1000 - $2) * 1000000)) >"$tmp/units/$1.entered"; }
first_beat_line() { grep -c "^grassfield-shell-watchdog: the $1 (pid $2) did not answer: no first beat $3 s after its start (the bound is $4 s): SIGKILL" "$tmp/err" || true; }
fresh; rm -f "$ui_beat"; age grassfield-shell.service 70; beat_on security; run 6; beat_off
desc="ST-L04: a shell that never wrote a beat, its unit running for 70 s, is killed with SIGKILL, once, at the 3rd look (the first question), and the journal says why"
check test "$(kills grassfield-shell.service)" = 1 -a "$(first_beat_line shell "$shell_pid" 70 60)" = 1
desc="ST-L04: the process that replaced it has its own 60 s: no second kill"
check test "$(grep -c "active running 5678" "$tmp/units/grassfield-shell.service")" = 1 -a "$(kills grassfield-shell.service)" = 1
fresh; rm -f "$ui_beat"; age grassfield-shell.service 30; beat_on security; run 12; beat_off
desc="ST-L04: a shell 30 s old that has not beaten yet is asked about again and not killed"
check test "$(kills grassfield-shell.service)" = 0 -a "$(grep -c -- "--user show -p ActiveEnterTimestampMonotonic --value grassfield-shell.service" "$tmp/log")" -ge 2
fresh; echo "999999999 5" >"$ui_beat"; unit grassfield-shell.service active running "$shell_pid"; age grassfield-shell.service 70; beat_on security; run 6; beat_off
desc="ST-L04: after a restart (the dead writer's line still in the file) the new process that never beats is killed as well, at the 3rd look"
check test "$(kills grassfield-shell.service)" = 1
fresh; rm -f "$ui_beat"; pressure 55.37 0.00; age grassfield-shell.service 70; beat_on security; run 8; beat_off
desc="ST-L04: on a loaded machine the bound is 120 s: 70 s without a first beat kills nothing"
check test "$(kills grassfield-shell.service)" = 0
fresh; rm -f "$ui_beat"; pressure 55.37 0.00; age grassfield-shell.service 130; beat_on security; run 6; beat_off
desc="ST-L04: on a loaded machine 130 s without a first beat is a hang: killed"
check test "$(kills grassfield-shell.service)" = 1 -a "$(first_beat_line shell "$shell_pid" 130 120)" = 1
fresh; rm -f "$ui_beat"; age grassfield-shell.service 70; unit grassfield-shell.service activating start 0; beat_on security; run 8; beat_off
desc="ST-L04: a unit that is not running is never killed, whatever its age"
check test "$(kills grassfield-shell.service)" = 0
fresh; rm -f "$ui_beat"; age grassfield-shell.service 70; beat_on security; run 6 FAKE_GONE=1; beat_off
desc="ST-L04: once the compositor is gone nothing is killed for a missing first beat either"
check test "$rc" = 0 -a "$(kills grassfield-shell.service)" = 0
fresh; rm -f "$sec_beat"; age grassfield-security.service 70; beat_on ui; run 6; beat_off
desc="ST-L04: a security process that never published its lock state, 70 s after its start, is killed the same way, and the person is told"
check test "$(kills grassfield-security.service)" = 1 -a "$(first_beat_line "security process" "$sec_pid" 70 60)" = 1 -a "$(notices)" = 1
# A machine that is only slow (review of ST-L04: on the bench a shell took about two minutes to start): the bound doubles
# after each kill for no first beat, and is the base one again once the unit has beaten.
fresh; rm -f "$ui_beat"; age grassfield-shell.service 70; beat_on security; run 14 FAKE_NEXT_AGE=90; beat_off
desc="ST-L04: a shell killed once for no first beat has twice the time at its next start: its replacement, 90 s old (1.5 times the bound) and not beating yet, is not killed"
check test "$(kills grassfield-shell.service)" = 1 -a "$(first_beat_line shell "$shell_pid" 70 60)" = 1
fresh; rm -f "$ui_beat"; age grassfield-shell.service 70; beat_on security; run 14 FAKE_NEXT_AGE=130; beat_off
desc="ST-L04: the doubled bound is a bound: a replacement 130 s old that never beat is killed (bound 120 s), and the one after it, as old, is not (bound 240 s)"
check test "$(kills grassfield-shell.service)" = 2 -a "$(first_beat_line shell 5678 130 120)" = 1
fresh; rm -f "$ui_beat"; pressure 55.37 0.00; age grassfield-shell.service 500; beat_on security; run 26 FAKE_NEXT_AGE=490; beat_off
desc="ST-L04: the bound never passes 480 s (loaded: 120, 240, 480, 480): a start that never beats is still killed each time"
check test "$(kills grassfield-shell.service)" -ge 4 -a "$(first_beat_line shell 5678 490 480)" -ge 2 -a "$(grep -c "the bound is 960 s" "$tmp/err")" = 0
# The replacement beats once (the helper below writes its line when the kill shows), then the unit restarts with a process
# 90 s old that never beats: the base bound applies again.
fresh; rm -f "$ui_beat"; age grassfield-shell.service 70; beat_on security
(for _ in $(seq 1 500); do grep -q -x -- "$(kill_line grassfield-shell.service)" "$tmp/log" && break; sleep 0.02; done
  echo "5678 1" >"$ui_beat"; sleep 0.5; unit grassfield-shell.service active running "$shell_pid") &
helper=$!
run 24 FAKE_NEXT_AGE=90 GRASSFIELD_WATCHDOG_PERIOD=0.2; wait "$helper" 2>/dev/null || true; beat_off
desc="ST-L04: once the unit has beaten, the base bound is back: a later start, 90 s old without a beat, is killed (bound 60 s)"
# (the later kills of this run are of the stand-in that beat once and stopped: the stale bound, not this one)
check test "$(first_beat_line shell "$shell_pid" 70 60)" = 1 -a "$(first_beat_line shell "$shell_pid" 90 60)" = 1 -a "$(grep -c "no first beat" "$tmp/err")" = 2

# A slow start is no hang (seen on the bench: a healthy shell killed 88 s after its start, 5 s after it had loaded): a process that
# uses the processor, or waits for the disk, has 240 s.
stat_of() { # <pid> <state> <seconds of processor time>, in /proc/<pid>/stat's format, with a name that holds a space and a bracket
  mkdir -p "$tmp/stat"
  echo "$1 (q) s) $2 1 1 1 0 -1 4194560 900 0 3 0 $(($3 * 90)) $(($3 * 10)) 0 0 20 0 9 0 100 0 0" >"$tmp/stat/$1"
}
fresh; rm -f "$ui_beat"; age grassfield-shell.service 88; stat_of "$shell_pid" R 63; beat_on security; run 6; beat_off
desc="ST-L04: a shell 88 s old that has not beaten but has worked all along (63 s of processor time) is starting, not hung: not killed"
check test "$(kills grassfield-shell.service)" = 0
fresh; rm -f "$ui_beat"; age grassfield-shell.service 88; stat_of "$shell_pid" D 2; beat_on security; run 6; beat_off
desc="ST-L04: nor is one that waits for the disk"
check test "$(kills grassfield-shell.service)" = 0
fresh; rm -f "$ui_beat"; age grassfield-shell.service 88; stat_of "$shell_pid" T 2; beat_on security; run 6; beat_off
desc="ST-L04: a stopped one that used 2 s in 88 is a hang: killed"
check test "$(kills grassfield-shell.service)" = 1 -a "$(first_beat_line shell "$shell_pid" 88 60)" = 1
fresh; rm -f "$ui_beat"; age grassfield-shell.service 250; stat_of "$shell_pid" R 240; beat_on security; run 6; beat_off
desc="ST-L04: one that works without end is killed after 240 s"
check test "$(kills grassfield-shell.service)" = 1 -a "$(first_beat_line shell "$shell_pid" 250 240)" = 1
fresh; rm -f "$ui_beat"; age grassfield-shell.service 70; stat_of "$shell_pid" S 40; beat_on security
(for _ in $(seq 1 500); do grep -q "ActiveEnterTimestampMonotonic --value grassfield-shell" "$tmp/log" && break; sleep 0.02; done
  sleep 0.1; echo 1020000000 >"$tmp/units/now") &
helper=$!
run 12 GRASSFIELD_WATCHDOG_PERIOD=0.2; wait "$helper" 2>/dev/null || true; beat_off
desc="ST-L04: one that worked, then waits for ever (nothing used since the question before, 20 s earlier) is killed at that question"
check test "$(kills grassfield-shell.service)" = 1 -a "$(first_beat_line shell "$shell_pid" 90 60)" = 1

# 5. ST-C02: a runtime folder nobody can write to. As root every folder can be written: not verified there.
if [ "$(id -u)" = 0 ]; then
  echo "SKIP: ST-C02 (the folder that cannot be written) needs an unprivileged user: NOT VERIFIED"
else
  fresh; chmod 500 "$tmp/run"; run 10; chmod 700 "$tmp/run"
  desc="ST-C02: with a runtime folder that cannot be written to, two beats that stopped kill nothing"
  check test "$(kills grassfield-shell.service)" = 0 -a "$(kills grassfield-security.service)" = 0
  desc="ST-C02: the journal says there is no room, and the person is told once, in plain words"
  check bash -c 'grep -q "^grassfield-shell-watchdog: no room in " "$2" && [[ $(grep -c " Notify " "$1") == 1 ]] && grep -q " Notify susssasa{sv}i Grassfield 0  No room left for the session’s temporary files Grassfield cannot check" "$1"' _ "$tmp/log" "$tmp/err"
  fresh; rm -f "$ui_beat"; age grassfield-shell.service 70; chmod 500 "$tmp/run"; run 6; chmod 700 "$tmp/run"
  desc="ST-C02: a first beat that cannot be written is no hang either"
  check test "$(kills grassfield-shell.service)" = 0
  # The folder can be written again after the notice: the beats come back, the notice goes. Looks 0.2 s apart: the next
  # question comes 6 looks after the notice, and the beats must be there by then on a loaded test machine. The folder opens
  # 0.3 s after the notice: the same look asks about the security process right after the shell, with the folder still shut.
  fresh; chmod 500 "$tmp/run"
  (for _ in $(seq 1 300); do grep -q " Notify " "$tmp/log" && break; sleep 0.02; done; sleep 0.3; chmod 700 "$tmp/run"; beat_on both
    for _ in $(seq 1 600); do [ -e "$tmp/ended" ] && break; sleep 0.02; done; beat_off) &
  bp=$!
  run 30 GRASSFIELD_WATCHDOG_PERIOD=0.2; : >"$tmp/ended"; wait "$bp" 2>/dev/null || true; rm -f "$tmp/ended"; chmod 700 "$tmp/run"
  desc="ST-C02: once the beats are written again the notice is withdrawn and nothing was killed"
  check bash -c '[[ $(grep -c "kill --kill-whom" "$1") == 0 ]] && grep -qx "busctl --user --auto-start=no --timeout=5 call org.freedesktop.Notifications /org/freedesktop/Notifications org.freedesktop.Notifications CloseNotification u 42" "$1"' _ "$tmp/log"
  # Room again, but the shell still silent: it is a hang after all.
  fresh; chmod 500 "$tmp/run"
  (for _ in $(seq 1 300); do grep -q " Notify " "$tmp/log" && break; sleep 0.02; done; sleep 0.3; chmod 700 "$tmp/run"; beat_on security
    for _ in $(seq 1 600); do [ -e "$tmp/ended" ] && break; sleep 0.02; done; beat_off) &
  bp=$!
  run 30 GRASSFIELD_WATCHDOG_PERIOD=0.2; : >"$tmp/ended"; wait "$bp" 2>/dev/null || true; rm -f "$tmp/ended"; chmod 700 "$tmp/run"
  desc="ST-C02: with room again, a shell that still does not beat is killed"
  check test "$(kills grassfield-shell.service)" = 1 -a "$(kills grassfield-security.service)" = 0
  desc="ST-C02: the probe leaves nothing of its own in the folder"
  check bash -c '! ls "$1" | grep -q "grassfield-probe-room"' _ "$tmp/run"
fi

# 6. ST-L11: the session's instance, read again from the user manager's environment when the security beat is missing.
other_beat=$tmp/run/grassfield-lock-state-other-sig
manager_env() { mkdir -p "$tmp/units"; printf '%s\n' "$@" >"$tmp/units/environment"; }
fresh; rm -f "$sec_beat"; manager_env "HOME=/home/x" "HYPRLAND_INSTANCE_SIGNATURE=other-sig" "WAYLAND_DISPLAY=wayland-1" "GRASSFIELD_SESSION=1"
sec_state locked 3 "$sec_pid" >"$other_beat"; beat_on ui; run 14; beat_off
desc="ST-L11: a probe started with an earlier session's instance finds the session's own in the user manager and watches its lock state: a security process silent there is killed at its 8th look"
check bash -c 'grep -q "^grassfield-shell-watchdog: the session.s instance changed in the user manager.s environment (\"test-sig\" when this probe started, \"other-sig\" now)" "$2" && [[ $(grep -cx "systemctl --user kill --kill-whom=main --signal=SIGKILL grassfield-security.service" "$1") == 1 ]]' _ "$tmp/log" "$tmp/err"
desc="ST-L11: session-gone is asked about that instance"
cat >"$tmp/lib/session-gone" <<'SH'
#!/bin/sh
echo "session-gone[${HYPRLAND_INSTANCE_SIGNATURE:-}|${WAYLAND_DISPLAY:-}]" >>"$FAKE_LOG"
[ "${FAKE_GONE:-0}" = 1 ] && exit 0
exit 1
SH
fresh; rm -f "$sec_beat"; manager_env "HYPRLAND_INSTANCE_SIGNATURE=other-sig" "WAYLAND_DISPLAY=wayland-1" "GRASSFIELD_SESSION=1"
sec_state locked 3 "$sec_pid" >"$other_beat"; beat_on ui; run 14; beat_off
check grep -qx "session-gone\[other-sig|wayland-1\]" "$tmp/log"
fresh; manager_env "HYPRLAND_INSTANCE_SIGNATURE=test-sig" "GRASSFIELD_SESSION=1"; sec_state locked 7 "$sec_pid" >"$sec_beat"; beat_on ui; run 10; beat_off
desc="ST-L11: the same instance in the manager changes nothing: the silent security process is killed at its 8th look as before"
check bash -c '[[ $(grep -cx "systemctl --user kill --kill-whom=main --signal=SIGKILL grassfield-security.service" "$1") == 1 ]] && ! grep -q "instance changed" "$2"' _ "$tmp/log" "$tmp/err"
fresh; manager_env "HOME=/home/x" "HYPRLAND_INSTANCE_SIGNATURE=test-sig"; sec_state locked 7 "$sec_pid" >"$sec_beat"; beat_on ui; run 20; beat_off
desc="ST-L11: a user manager whose environment has no GRASSFIELD_SESSION=1 any more is no Grassfield session: the probe ends and kills nothing"
check bash -c '[[ $3 == 0 ]] && grep -q "this is not a Grassfield session: nothing more watched" "$2" && ! grep -q "kill --kill-whom" "$1"' _ "$tmp/log" "$tmp/err" "$rc"

# 7. ST-L02: no notification server (the shell owns it), and neither process.
fresh; unit grassfield-security.service failed failed 0; beat_on ui; run 4 FAKE_NO_SERVER=1; beat_off
desc="ST-L02: with no notification server the compositor shows the notice: hyprctl notify <icon> <time_ms> <color> <message>, to the session's instance, with the key that logs out"
check bash -c '[[ $(grep -c "^hyprctl" "$1") == 1 ]] && grep -q "^hyprctl\[test-sig\] notify 0 30000 0 The lock screen and password prompts are not running\. They stopped several times in a row\..* To log out, press Super+Shift+Q\.$" "$1" && grep -q "the compositor shows the notice" "$2"' _ "$tmp/log" "$tmp/err"
fresh; unit grassfield-security.service failed failed 0; beat_on ui; run 4 FAKE_NO_SERVER=1 GRASSFIELD_LANG=fr; beat_off
desc="ST-L02: in French under GRASSFIELD_LANG=fr"
check grep -q "^hyprctl\[test-sig\] notify 0 30000 0 L’écran de verrouillage .* Pour fermer la session, appuyez sur Super+Maj+Q\.$" "$tmp/log"
both_down() { mkdir -p -m 700 "$tmp/run/grassfield"; echo "loop 12 3" >"$tmp/run/grassfield/shell-safe-mode"; unit grassfield-shell.service inactive dead 0; unit grassfield-security.service failed failed 0; }
mark=$tmp/run/grassfield/session-unusable
fresh; both_down; age graphical-session.target 70; run 5 FAKE_NO_SERVER=1
desc="ST-L02: the shell in safe mode and the security unit failed: the compositor says that Grassfield could not start, once, the key named once"
check bash -c '[[ $(grep -c "^hyprctl" "$1") == 1 ]] && grep -q "^hyprctl\[test-sig\] notify 0 30000 0 Grassfield could not start\. The menu bar, the Dock and the lock screen are not running\. Your open apps keep running\. Grassfield keeps trying\. To log out, press Super+Shift+Q\.$" "$1"' _ "$tmp/log"
desc="ST-L02: in a session 70 s old the mark for grassfield-login is left (empty, 0600): it counts a session that did not work"
check bash -c '[[ -f $1 && ! -s $1 && $(stat -c %a "$1") == 600 ]]' _ "$mark"
desc="ST-L02: the shell's unit is still never started or reset, and nothing ends the session"
check test "$(grep -c -E "systemctl --user (start|reset-failed|restart|stop).*grassfield-shell|uwsm|dispatch|session-end" "$tmp/log" || true)" = 0
fresh; both_down; age graphical-session.target 3000; run 5 FAKE_NO_SERVER=1
desc="ST-L02: in a session that had run for 50 minutes the notice is the same and no mark is left"
check bash -c '[[ $(grep -c "^hyprctl.* notify 0 30000 0 Grassfield could not start" "$1") == 1 && ! -e $2 ]]' _ "$tmp/log" "$mark"
fresh; both_down; run 5 FAKE_NO_SERVER=1
desc="ST-L02: a session whose age cannot be read leaves no mark"
check test ! -e "$mark"
fresh; both_down; age graphical-session.target 70; run 5
desc="ST-L02: where a notification server does answer, the same words go through it"
check bash -c '[[ $(grep -c "^hyprctl" "$1") == 0 ]] && grep -q " Notify susssasa{sv}i Grassfield 0  Grassfield could not start The menu bar, the Dock and the lock screen are not running.* To log out, press Super+Shift+Q\." "$1"' _ "$tmp/log"
fresh; unit grassfield-security.service failed failed 0; age graphical-session.target 70; beat_on ui; run 5 FAKE_NO_SERVER=1; beat_off
desc="ST-L02: a failed security unit beside a shell that runs is not \"neither process\": no mark"
check test ! -e "$mark"
# The mark goes when the security process beats again (the probe started it).
fresh; both_down; age graphical-session.target 70
(for _ in $(seq 1 200); do grep -q "^systemctl --user start --no-block grassfield-security.service$" "$tmp/log" && break; sleep 0.02; done
  unit grassfield-security.service active running "$sec_pid"; n=10
  for _ in $(seq 1 40); do n=$((n + 1)); sec_state unlocked "$n" "$sec_pid" >"$sec_beat.new" && mv -f "$sec_beat.new" "$sec_beat"; sleep 0.02; done) &
bp=$!
run 20 FAKE_NO_SERVER=1; wait "$bp" 2>/dev/null || true
desc="ST-L02: the mark is removed once the security process beats again (it draws the safe mode notice)"
check bash -c 'grep -q "neither the shell nor the security process runs 70 s after the session.s start" "$2" && [[ ! -e $1 ]]' _ "$mark" "$tmp/err"

# 8. The helper itself.
h=$root/packaging/bin/grassfield-shell-watchdog
desc="the helper clears Quickshell's option variables, kills at 8 looks (12 loaded) of 10 s, and never stops, restarts or unlocks; it starts and resets the security unit only"
check bash -c 'grep -qx "unset QS_CONFIG_PATH QS_CONFIG_NAME QS_MANIFEST" "$1" && grep -qx "STALE_MAX=8" "$1" && grep -qx "STALE_MAX_LOADED=12" "$1" &&
  grep -qx "period=\${GRASSFIELD_WATCHDOG_PERIOD:-10}" "$1" &&
  ! grep -v "^ *#" "$1" | grep -qE "systemctl[^#]*(stop|restart)|unlock|sudo|pkexec|\bqs\b" &&
  [[ $(grep -v "^ *#" "$1" | grep -cE "systemctl --user (start|reset-failed)") == 2 ]] &&
  [[ $(grep -v "^ *#" "$1" | grep -E "systemctl --user (start|reset-failed)" | grep -vc "grassfield-security.service") == 0 ]]' _ "$h"
desc="the timing: a stall shorter than 65 s is never killed, one longer than 95 s always is (beats every 2-3 s, looks every 10 s)"
check bash -c 'p=10; k=8; beat=3; ((k * p - beat >= 65 && k * p + p <= 95))'
desc="ST-L04, ST-L02: the bounds of a first beat (60 s, 120 s loaded), of the early question and of a young session are the documented ones"
check bash -c 'grep -qx "FIRST_BEAT=60" "$1" && grep -qx "FIRST_BEAT_LOADED=120" "$1" && grep -qx "FIRST_BEAT_MAX=480" "$1" && grep -qx "FIRST_BEAT_WORKING=240" "$1" && grep -qx "FIRST_QUESTION=3" "$1" && grep -qx "NEW_ASK=2" "$1" && grep -qx "UNUSABLE_SECONDS=120" "$1"' _ "$h"
desc="ST-L02: the key the notice names is the one the session binds to Log out"
check bash -c 'grep -q "To log out, press Super+Shift+Q\\." "$1" && grep -q "^bind(\"SUPER + SHIFT + Q\", \"Log out\"," "$2"' _ "$h" "$root/config/hypr/grassfield/bindings.lua"
desc="the beats it reads are the ones written: the shell's (ShellHealth, ProcessHealth.beatPath) and the lock state (LockState.fileName)"
check bash -c 'grep -q "grassfield-shell-beat" "$1" && grep -q "\"/grassfield-shell-beat\"" "$2" && grep -q "return \"grassfield-lock-state-\" + id;" "$3" && grep -q "security_beat=\$XDG_RUNTIME_DIR/grassfield-lock-state-" "$1"' _ "$h" "$root/shell/services/ProcessHealth.js" "$root/shell/lib/LockState.js"
exit $fail
