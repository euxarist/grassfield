#!/usr/bin/env bash
# Stability audit of 2026-12-30, ST-L01 and ST-L03: packaging/bin/grassfield-login, run for real (no dry run) with fake
# sessions on a fixture root.
#   ST-L01 (ADR-0041 step 6b): a compositor crash is found by Hyprland's own report (the real one of Hyprland 0.57.2,
#   tests/fixtures/login/hyprland-0.57.2-crash-report.txt, written by `Hyprland` aborting at its start in the development
#   container), judged by its backtrace alone, left for the next session in login-compositor-crash, counted as a quick exit
#   is, and forgotten once a session ended without one.
#   ST-L03: the session's configuration is verified before the session, in a bounded time, and no outcome of the verify keeps
#   the session from starting.
set -euo pipefail
export GRASSFIELD_DEV=1
unset GRASSFIELD_SESSION WAYLAND_DISPLAY HYPRLAND_INSTANCE_SIGNATURE
root=$(git -C "$(dirname "$0")" rev-parse --show-toplevel)
tmp=$(mktemp -d "${GRASSFIELD_TEST_TMP:-${TMPDIR:-/tmp}}/login-crash.XXXXXX")
trap 'rm -rf "$tmp"' EXIT
fail=0
check() { if "$@"; then echo "PASS: $desc"; else echo "FAIL: $desc"; fail=1; fi; }
login=$root/packaging/bin/grassfield-login
real=$root/tests/fixtures/login/hyprland-0.57.2-crash-report.txt
exec </dev/null

# The fixture root: two sessions. The Grassfield one is `Hyprland --config FILE` as the real Exec line ends (the verify reads
# that file's path); "Hyprland" is the fake below, which is the session when it is not asked to verify.
fx=$tmp/root
home=$tmp/home
state=$home/.state/grassfield
reports=$home/.cache/hyprland
mkdir -p "$fx/usr/share/wayland-sessions" "$fx/usr/local/share/wayland-sessions" "$fx/usr/share/grassfield/hypr" "$home/.cache" "$tmp/bin"
printf -- '-- the session configuration\n' >"$fx/usr/share/grassfield/hypr/session.lua"
printf '[Desktop Entry]\nName=Grassfield\nExec=Hyprland --config /usr/share/grassfield/hypr/session.lua\n' >"$fx/usr/share/wayland-sessions/grassfield.desktop"
printf '[Desktop Entry]\nName=Omarchy\nExec=%s/bin/omarchy-session\n' "$tmp" >"$fx/usr/local/share/wayland-sessions/omarchy.desktop"

# What a session does is read from $tmp/plan, one word a line, in order:
#   pid            leave this process's PID as session.lua leaves its compositor's
#   wrongpid       leave another PID (a number no report is named after)
#   crash KIND     write Hyprland's report for this PID: plain (the real report), extension (a frame in the extension),
#                  loaded (the extension in the plugin list and in the log's tail, in no frame)
#   stray KIND     the same for another PID: another Hyprland of this person (a nested one)
#   live N         stay N seconds
#   peek           copy the finding as this session reads it (its first line) to $tmp/during
#   unusable       leave the liveness probe's mark of a session that never showed a desktop (ST-L02)
#   plant          leave a link and a directory named as reports are
# What --verify-config answers is in $tmp/verify: ok, error, slow, hang, silent or crash.
cat >"$tmp/bin/Hyprland" <<'SH'
#!/bin/bash
report() { # <kind> <pid>
  mkdir -p "$FAKE_REPORTS"
  out=$FAKE_REPORTS/hyprlandCrashReport$2.txt
  case $1 in
    plain) cp "$FAKE_REAL" "$out" ;;
    extension)
      awk '{ print } /^Backtrace:/ { print "\t#0 | /usr/lib/grassfield/grassfield-compositor.so(+0x1c2f40) [0x7f4006dc2f40]"; print "\t\tgf::titlebars::onRender()"; print "\t\t??:?" }' "$FAKE_REAL" >"$out" ;;
    loaded)
      awk '/^System info:/ { print "Hyprland seems to be running with plugins. This crash might not be Hyprland'"'"'s fault."; print "Plugins:"; print "\tgrassfield-compositor (Grassfield) 1.0.0"; print "" } { print } END { print "DEBUG ]: [grassfield-compositor] titlebars: 3 windows" }' "$FAKE_REAL" >"$out" ;;
  esac
}
if [[ " $* " == *" --verify-config "* ]]; then
  printf '%s\n' "$*" >>"$FAKE_DIR/verify.log"
  case $(cat "$FAKE_DIR/verify" 2>/dev/null) in
    error)
      printf 'DEBUG ]: parsing\n======== Config parsing result:\n\nrequire("grassfield.core"): /usr/share/grassfield/hypr/grassfield/core.lua:1: boom\n'
      exit 1 ;;
    hang) sleep 30; printf '======== Config parsing result:\n\nconfig ok\n'; exit 0 ;;
    slow)
      printf 'DEBUG ]: parsing\n======== Config parsing result:\n\nrequire("grassfield.forwarding"): /usr/share/grassfield/hypr/grassfield/forwarding.lua:202: [Lua] execution timed out in config reload\n'
      exit 1 ;;
    silent) exit 1 ;;
    crash) report plain $$; kill -ABRT $$ ;;
    *) printf '======== Config parsing result:\n\nconfig ok\n'; exit 0 ;;
  esac
fi
echo grassfield >>"$FAKE_DIR/sessions.log"
while read -r word arg; do
  case $word in
    pid) echo $$ >"$FAKE_STATE/login-compositor-pid" ;;
    wrongpid) echo 4194999 >"$FAKE_STATE/login-compositor-pid" ;;
    crash) report "$arg" $$ ;;
    stray) report "$arg" 4194998 ;;
    live) sleep "$arg" ;;
    peek) head -n 1 "$FAKE_STATE/login-compositor-crash" >"$FAKE_DIR/during" 2>/dev/null ;;
    unusable) mkdir -p "$XDG_RUNTIME_DIR/grassfield"; : >"$XDG_RUNTIME_DIR/grassfield/session-unusable" ;;
    plant) mkdir -p "$FAKE_REPORTS/hyprlandCrashReport78.txt"; ln -s "$FAKE_DIR/elsewhere" "$FAKE_REPORTS/hyprlandCrashReport77.txt" ;;
  esac
done <"$FAKE_DIR/plan"
exit 3
SH
printf '#!/bin/sh\necho omarchy >>"$FAKE_DIR/sessions.log"\nexit 0\n' >"$tmp/bin/omarchy-session"
chmod +x "$tmp/bin/Hyprland" "$tmp/bin/omarchy-session"

start() { # the login, as greetd runs it; QUICK seconds default 0: no end is a quick one unless a case asks for it
  status=0
  FAKE_DIR=$tmp FAKE_STATE=$state FAKE_REPORTS=$reports FAKE_REAL=$real PATH="$tmp/bin:$PATH" HOME=$home XDG_CONFIG_HOME=$home/.config \
    XDG_STATE_HOME=$home/.state XDG_CACHE_HOME=$home/.cache XDG_RUNTIME_DIR=$tmp/run GRASSFIELD_LOGIN_ROOT=$fx GRASSFIELD_LOGIN_QUICK_SECONDS=${QUICK:-0} \
    GRASSFIELD_LOGIN_VERIFY_SECONDS=${VERIFY:-5} sh "$login" start 2>>"$tmp/login.err" || status=$?
}
plan() { printf '%s\n' "$@" >"$tmp/plan"; }
crash_kind() { head -n 1 "$state/login-compositor-crash" 2>/dev/null || echo none; }
count() { sed -n 's/^grassfield //p' "$state/login-quick-exits" 2>/dev/null || true; }
echo ok >"$tmp/verify"

desc="the fixture is Hyprland's own report: a backtrace, then the log's tail, and no word of the extension"
check bash -c 'grep -qx "Backtrace:" "$1" && grep -qx "Log tail:" "$1" && grep -q "^Hyprland received signal" "$1" && ! grep -q grassfield "$1"' _ "$real"

# ---- ST-L01 ----
desc="a session that ends without a crash leaves nothing: no finding, no marker, no PID, its count at 0, its exit status the login's"
plan pid "live 0.3"
start
check bash -c '[[ $1 == 3 && $2 == none && ! -e $3/login-session-start && ! -e $3/login-compositor-pid && $4 == 0 ]]' _ "$status" "$(crash_kind)" "$state" "$(count)"

desc="the compositor crashed with a frame in the extension: the finding is \`extension\`, with the report's path, and the journal says so"
plan pid "live 0.3" "crash extension"
start
check bash -c '[[ $1 == extension ]] && sed -n 2p "$2/login-compositor-crash" | grep -q "^$3/hyprlandCrashReport[0-9]*\.txt$" && grep -q "the compositor of the last Grassfield session crashed (.*): extension" "$4"' _ "$(crash_kind)" "$state" "$reports" "$tmp/login.err"
desc="a crash counts as a quick exit does, though the session lived past the threshold"
check test "$(count)" = 1

desc="the finding lasts through the session that follows (a reload reads it again), and goes when that session ends without a crash"
plan pid peek "live 0.3"
start
check bash -c '[[ $(cat "$1/during" 2>/dev/null) == extension && $2 == none && $3 == 0 ]]' _ "$tmp" "$(crash_kind)" "$(count)"

desc="a crash outside the extension, the extension loaded (named in the plugin list and the log's tail, in no frame): \`other\`"
plan pid "live 0.3" "crash loaded"
start
check test "$(crash_kind)" = other
desc="Hyprland's report as it is (no extension anywhere): \`other\`"
plan pid "live 0.3" "crash plain"
start
check test "$(crash_kind)" = other

desc="two crashes in a row: the next login starts the other session, once, and the finding waits for the Grassfield session after it"
check test "$(count)" = 2
plan pid "live 0.3"
start
check bash -c '[[ $(tail -n 1 "$1/sessions.log") == omarchy && $2 == other ]]' _ "$tmp" "$(crash_kind)"
start
check bash -c '[[ $(tail -n 1 "$1/sessions.log") == grassfield && $2 == none ]]' _ "$tmp" "$(crash_kind)"
HOME=$home XDG_CONFIG_HOME=$home/.config XDG_STATE_HOME=$home/.state sh "$login" set grassfield >/dev/null

desc="another Hyprland of this person crashed meanwhile (a nested one): not this session's crash, whose PID is known"
plan pid "live 0.3" "stray extension"
start
check bash -c '[[ $1 == none && $2 == 0 ]]' _ "$(crash_kind)" "$(count)"

desc="no PID left (the compositor died before its configuration ran): a report newer than the session's start is its crash"
plan "live 0.3" "crash extension"
start
check test "$(crash_kind)" = extension
desc="reports older than the session's start are nobody's crash"
HOME=$home XDG_CONFIG_HOME=$home/.config XDG_STATE_HOME=$home/.state sh "$login" set grassfield >/dev/null
touch -d '2020-01-01' "$reports"/hyprlandCrashReport*.txt
plan "live 0.3"
start
check test "$(crash_kind)" = none
desc="a report that is a link, or a directory of that name, is not read"
rm -f "$reports"/hyprlandCrashReport*; printf 'Backtrace:\n\t#0 | grassfield-compositor.so\n' >"$tmp/elsewhere"
plan "live 0.3" plant
start
check test "$(crash_kind)" = none
rm -rf "$reports"/hyprlandCrashReport*

desc="a wrong PID in a fresh file finds no report (the file is only ever the session's own compositor's: compositor.lua record_pid)"
plan wrongpid "live 0.3" "crash plain"
start
check test "$(crash_kind)" = none
rm -f "$reports"/hyprlandCrashReport*

desc="the login was killed with its session: the crash is found at the next start, before that session runs, and counted nowhere"
plan pid "live 30"
( FAKE_DIR=$tmp FAKE_STATE=$state FAKE_REPORTS=$reports FAKE_REAL=$real PATH="$tmp/bin:$PATH" HOME=$home XDG_CONFIG_HOME=$home/.config \
  XDG_STATE_HOME=$home/.state XDG_CACHE_HOME=$home/.cache GRASSFIELD_LOGIN_ROOT=$fx GRASSFIELD_LOGIN_QUICK_SECONDS=0 exec sh "$login" start 2>/dev/null ) &
lp=$!
t=0; while [[ ! -s $state/login-compositor-pid && $t -lt 50 ]]; do sleep 0.1; t=$((t + 1)); done
sp=$(cat "$state/login-compositor-pid")
kill -KILL "$lp"; wait "$lp" 2>/dev/null || true
awk '{ print } /^Backtrace:/ { print "\t#0 | /usr/lib/grassfield/grassfield-compositor.so(+0x10) [0x1]" }' "$real" >"$reports/hyprlandCrashReport$sp.txt"
pkill -KILL -P "$sp" 2>/dev/null || true
kill -KILL "$sp" 2>/dev/null || true
plan pid peek "live 0.3"
rm -f "$tmp/during"; start
check bash -c '[[ $(cat "$1/during" 2>/dev/null) == extension && $2 == none && $3 == 0 ]]' _ "$tmp" "$(crash_kind)" "$(count)"
rm -f "$reports"/hyprlandCrashReport*

desc="the Omarchy session is not judged, and leaves what a Grassfield session left"
HOME=$home XDG_CONFIG_HOME=$home/.config XDG_STATE_HOME=$home/.state sh "$login" set omarchy >/dev/null
printf 'extension\n/x\n' >"$state/login-compositor-crash"
start
check bash -c '[[ $(tail -n 1 "$1/sessions.log") == omarchy && $2 == extension && ! -e $3/login-session-start ]]' _ "$tmp" "$(crash_kind)" "$state"
HOME=$home XDG_CONFIG_HOME=$home/.config XDG_STATE_HOME=$home/.state sh "$login" set grassfield >/dev/null
rm -f "$state/login-compositor-crash"

desc="a quick end that is a crash too is counted once"
plan pid "live 0.1" "crash plain"
QUICK=20 start
check test "$(count)" = 1
HOME=$home XDG_CONFIG_HOME=$home/.config XDG_STATE_HOME=$home/.state sh "$login" set grassfield >/dev/null
rm -f "$reports"/hyprlandCrashReport* "$state/login-compositor-crash"

# ---- ST-L02, this script's part: a session the liveness probe marked as never usable counts as a quick exit ----
desc="a session that never showed a desktop (the probe's mark at its end) counts as a quick exit, and the mark goes"
plan pid "live 0.2" unusable
start
check bash -c '[[ $1 == 1 && ! -e $2/run/grassfield/session-unusable && $3 == none ]] && grep -q "never showed a desktop" "$2/login.err"' _ "$(count)" "$tmp" "$(crash_kind)"
desc="a mark an earlier session left is not this session's: removed at the start, nothing counted"
mkdir -p "$tmp/run/grassfield"; : >"$tmp/run/grassfield/session-unusable"
plan pid "live 0.2"
start
check bash -c '[[ $1 == 0 && ! -e $2/run/grassfield/session-unusable ]]' _ "$(count)" "$tmp"
desc="a runtime directory that is a link is not read"
rm -rf "$tmp/run/grassfield"; mkdir -p "$tmp/run-elsewhere"; ln -s "$tmp/run-elsewhere" "$tmp/run/grassfield"
plan pid "live 0.2" unusable
start
check bash -c '[[ $1 == 0 && -e $2/run-elsewhere/session-unusable ]]' _ "$(count)" "$tmp"
rm -rf "$tmp/run/grassfield" "$tmp/run-elsewhere"

# ---- ST-L03 ----
desc="the configuration of the session line is verified before the session, as Hyprland --verify-config reads it"
: >"$tmp/verify.log"; plan "live 0.1"
start
check bash -c '[[ $(cat "$1/verify.log") == "--verify-config --config $2/usr/share/grassfield/hypr/session.lua" && ! -e $3/login-config-error && $(tail -n 1 "$1/sessions.log") == grassfield ]]' _ "$tmp" "$fx" "$state"
desc="an error Hyprland names: kept for the session to say, written to the journal, and the session starts all the same"
echo error >"$tmp/verify"; : >"$tmp/sessions.log"; : >"$tmp/login.err"
start
check bash -c '[[ $1 == 3 && $(cat "$2/sessions.log") == grassfield ]] && grep -qx "require(\"grassfield.core\"): /usr/share/grassfield/hypr/grassfield/core.lua:1: boom" "$3/login-config-error" && [[ $(wc -l <"$3/login-config-error") == 1 ]] && grep -q "session.lua has an error (Hyprland --verify-config)" "$2/login.err"' _ "$status" "$tmp" "$state"
desc="the next login whose configuration verifies removes it"
echo ok >"$tmp/verify"
start
check test ! -e "$state/login-config-error"
desc="a verify that hangs is cut off at its bound: the session starts, and nothing is said of the configuration"
echo hang >"$tmp/verify"; : >"$tmp/sessions.log"; printf 'old\n' >"$state/login-config-error"
t0=$(date +%s); VERIFY=1 start; t1=$(date +%s)
check bash -c '[[ $(cat "$1/sessions.log") == grassfield && ! -e $2/login-config-error && $(($4 - $3)) -lt 10 ]]' _ "$tmp" "$state" "$t0" "$t1"
desc="a computer too slow to read the configuration in Hyprland's time is not told that it is broken"
echo slow >"$tmp/verify"; : >"$tmp/sessions.log"
start
check bash -c '[[ $(cat "$1/sessions.log") == grassfield && ! -e $2/login-config-error ]]' _ "$tmp" "$state"
desc="a verify that fails without a verdict says nothing"
echo silent >"$tmp/verify"; : >"$tmp/sessions.log"
start
check bash -c '[[ $(cat "$1/sessions.log") == grassfield && ! -e $2/login-config-error ]]' _ "$tmp" "$state"
desc="a verify that crashes says nothing, and its own report is not taken for the session's crash"
echo crash >"$tmp/verify"; : >"$tmp/sessions.log"; plan "live 0.3"
start
check bash -c '[[ $(cat "$1/sessions.log") == grassfield && ! -e $2/login-config-error && $3 == none ]]' _ "$tmp" "$state" "$(crash_kind)"
rm -f "$reports"/hyprlandCrashReport*
desc="no Hyprland to ask: the session line is still started (here it fails, as it would), and nothing is said"
echo ok >"$tmp/verify"; mkdir -p "$tmp/nobin"
for tool in sh env cut sed head find awk mkdir rm mv dirname id getent cat printf grep; do ln -sf "$(command -v $tool)" "$tmp/nobin/$tool" 2>/dev/null || true; done
status=0; FAKE_DIR=$tmp PATH="$tmp/nobin" HOME=$home XDG_CONFIG_HOME=$home/.config XDG_STATE_HOME=$home/.state XDG_CACHE_HOME=$home/.cache \
  GRASSFIELD_LOGIN_ROOT=$fx "$tmp/nobin/sh" "$login" start 2>/dev/null || status=$?
check bash -c '[[ $1 != 0 && ! -e $2/login-config-error ]]' _ "$status" "$state"
HOME=$home XDG_CONFIG_HOME=$home/.config XDG_STATE_HOME=$home/.state sh "$login" set omarchy >/dev/null
desc="the Omarchy session's configuration is not Grassfield's to verify"
: >"$tmp/verify.log"
start
check test ! -s "$tmp/verify.log"
desc="a dry run verifies nothing and leaves no marker"
HOME=$home XDG_CONFIG_HOME=$home/.config XDG_STATE_HOME=$home/.state sh "$login" set grassfield >/dev/null
out=$(PATH="$tmp/bin:$PATH" HOME=$home XDG_CONFIG_HOME=$home/.config XDG_STATE_HOME=$home/.state GRASSFIELD_LOGIN_ROOT=$fx GRASSFIELD_LOGIN_DRY_RUN=1 sh "$login" start)
check bash -c '[[ $1 == "Hyprland --config /usr/share/grassfield/hypr/session.lua" && ! -s $2/verify.log && ! -e $3/login-session-start ]]' _ "$out" "$tmp" "$state"

# The real Exec line ends as the fixture's does: the verify finds its file.
desc="the installed session line names its configuration the way the verify reads it"
check bash -c 'sed -n "s/^Exec=//p" "$1" | grep -q " Hyprland --config /usr/share/grassfield/hypr/session\.lua$"' _ "$root/packaging/wayland-sessions/grassfield.desktop"

exit $fail
