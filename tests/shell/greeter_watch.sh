#!/usr/bin/env bash
# Stability audit of 2026-12-30, ST-L06: a login screen that hangs is ended, so that greetd starts one again (and Omarchy's at
# the third start in 300 s, as before). packaging/greetd/greeter run for real with stand-ins for what it starts and asks:
#   Hyprland    plays the login screen's compositor: writes its instance's lock, starts the UI or not, stays, ends;
#   quickshell  the UI (a process of that name whose environment names the instance), and the question the watcher asks it;
#   hyprctl     the question the watcher asks the compositor.
# The watcher's period is 0.2 s here (GRASSFIELD_GREETER_WATCH_PERIOD, a development process's hook); its bounds are counted
# in looks and are the installed ones: 4 looks without an answer after one, 6 answers of the compositor without a UI.
set -euo pipefail
export GRASSFIELD_DEV=1
unset GRASSFIELD_SESSION GRASSFIELD_GREETER_DRY_RUN GRASSFIELD_GREETER_ROOT
root=$(git -C "$(dirname "$0")" rev-parse --show-toplevel)
tmp=$(mktemp -d "${GRASSFIELD_TEST_TMP:-${TMPDIR:-/tmp}}/greeter-watch.XXXXXX")
# Only what this test started: every stand-in runs from $tmp/bin.
trap 'pkill -KILL -f "$tmp/bin/" 2>/dev/null || true; rm -rf "$tmp"' EXIT
fail=0
check() { if "$@"; then echo "PASS: $desc"; else echo "FAIL: $desc"; fail=1; fi; }
greeter=$root/packaging/greetd/greeter
for tool in setpriv timeout pgrep; do command -v "$tool" >/dev/null || { echo "SKIP: greeter_watch: no $tool"; exit 0; }; done
exec </dev/null
sig="gw$$_1_2"

mkdir -p "$tmp/bin" "$tmp/rt"
chmod 700 "$tmp/rt"
# Hyprland: asked to verify, it says the configuration loads (the greeter asks first). As the login screen it follows
# $tmp/play, one word a line:
#   lock           write the instance's lock, as Hyprland does (its PID on the first line)
#   ui             start the UI
#   apart          leave the UI behind at its own end, as Hyprland does with one that hangs
#   idle N         stay N tenths of a second
#   deaf           ignore SIGTERM from here on (what it starts ignores it too)
#   exit N         end with that status
cat >"$tmp/bin/Hyprland" <<'SH'
#!/bin/bash
if [[ ${1:-} == --verify-config ]]; then echo "config ok"; exit 0; fi
ui=''
trap '[[ -n $ui ]] && kill -KILL "$ui" 2>/dev/null' EXIT
while read -r word arg; do
  case $word in
    lock) mkdir -p "$XDG_RUNTIME_DIR/hypr/$FAKE_SIG" && printf '%s\nwayland-1\n' "$$" >"$XDG_RUNTIME_DIR/hypr/$FAKE_SIG/hyprland.lock" ;;
    ui) HYPRLAND_INSTANCE_SIGNATURE=$FAKE_SIG "$FAKE_DIR/bin/quickshell" --path /usr/share/grassfield/greeter/ui/shell.qml & ui=$!; echo "$ui" >"$FAKE_DIR/uipid" ;;
    apart) trap - EXIT ;;
    idle) for ((i = 0; i < arg; i++)); do sleep 0.1; done ;;
    deaf) trap '' TERM ;;
    exit) exit "$arg" ;;
  esac
done <"$FAKE_DIR/play"
exit 0
SH
# What a question is answered: the plan of $1, words `STATE:N` (that state for N questions) ending in a plain `STATE` (from
# then on), read at the question counted in $2. Counted in questions, never in time: a slow computer changes nothing.
cat >"$tmp/bin/phase" <<'SH'
#!/bin/bash
n=$(cat "$2" 2>/dev/null || echo 0)
echo $((n + 1)) >"$2"
state=''
for word in $(cat "$1" 2>/dev/null); do
  state=${word%%:*}
  [[ $word == *:* ]] || break
  ((n < ${word##*:})) && break
  n=$((n - ${word##*:}))
done
echo "$state"
SH
# hyprctl: `--instance SIG layers`, answered as $tmp/compositor plans: up (the UI's layer is there), bare (it answers, no layer
# of the UI), refuse (no socket).
cat >"$tmp/bin/hyprctl" <<'SH'
#!/bin/bash
echo "hyprctl $*" >>"$FAKE_DIR/asked"
[[ "$1 $2 $3" == "--instance $FAKE_SIG layers" ]] || exit 4
case $("$FAKE_DIR/bin/phase" "$FAKE_DIR/compositor" "$FAKE_DIR/compositor.n") in
  up) echo "Layer 5d: xywh: 0 0 1920 1080, namespace: grassfield-greeter, pid: 4242"; exit 0 ;;
  bare) echo "Monitor eDP-1:"; exit 0 ;;
esac
exit 4
SH
# quickshell: the UI itself, or `ipc --pid PID show`, answered as $tmp/ui plans: up, gone (no such instance), hang (the thread
# that draws hangs: no answer).
cat >"$tmp/bin/quickshell" <<'SH'
#!/bin/bash
if [[ ${1:-} != ipc ]]; then
  while :; do sleep 0.1; done
fi
echo "quickshell $*" >>"$FAKE_DIR/asked"
[[ "$2 $3 $4" == "--pid $(cat "$FAKE_DIR/uipid" 2>/dev/null) show" ]] || exit 255
case $("$FAKE_DIR/bin/phase" "$FAKE_DIR/ui" "$FAKE_DIR/ui.n") in
  up) exit 0 ;;
  hang) sleep 30; exit 1 ;;
esac
exit 255
SH
# systemd-cat: the command it is given, or its input into the journal's stand-in.
cat >"$tmp/bin/systemd-cat" <<'SH'
#!/bin/sh
shift
if [ $# -gt 0 ]; then exec "$@"; fi
cat >>"$FAKE_DIR/journal"
SH
printf '#!/bin/sh\nexit 0\n' >"$tmp/bin/systemd-inhibit"
chmod +x "$tmp/bin"/*

play() { printf '%s\n' "$@" >"$tmp/play"; }
state() { echo "$1" >"$tmp/compositor"; echo "$2" >"$tmp/ui"; } # <the compositor's plan> <the UI's>
# The login screen, as greetd runs it, in a shell of its own (which reports the signal that ended the screen to nobody);
# `status` is how it ended (143: SIGTERM, 137: SIGKILL), `took` how long it lasted.
run_screen() {
  local t0=$SECONDS
  status=0
  (
    exec 2>/dev/null
    FAKE_DIR=$tmp FAKE_SIG=$sig XDG_RUNTIME_DIR=$tmp/rt PATH="$tmp/bin:$PATH" GRASSFIELD_GREETER_WATCH_PERIOD=${PERIOD:-0.2} \
      timeout -k 1 90 bash "$greeter" "$(id -un)" >/dev/null
    exit $?
  ) || status=$?
  took=$((SECONDS - t0))
}
screen() {
  : >"$tmp/journal"; : >"$tmp/asked"; rm -rf "$tmp/rt/hypr" "$tmp/uipid" "$tmp/compositor.n" "$tmp/ui.n"
  run_screen
}

desc="a login screen whose compositor and UI answer is left alone, and ends by itself"
state up up
play lock ui "idle 80" "exit 0"
screen
check bash -c '[[ $1 == 0 && ! -s $2/journal ]] && grep -q "^hyprctl --instance $3 layers$" "$2/asked" && grep -q "^quickshell ipc --pid $(cat "$2/uipid") show$" "$2/asked"' _ "$status" "$tmp" "$sig"

desc="its UI answered, then hangs (the question is not answered in its 8 s): ended at the fourth silence, and the journal says why"
state up "up:2 hang"
play lock ui "idle 800" "exit 0"
screen
check bash -c '[[ $1 == 143 && $2 -ge 30 ]] && grep -q "the login screen hangs (its screen did not answer 4 times in a row" "$3/journal" && [[ $(cat "$3/ui.n") == 6 ]]' _ "$status" "$took" "$tmp"

desc="a UI that hangs does not outlive its login screen: it is ended with it"
state up "up:2 gone"
play lock ui apart "idle 300" "exit 0"
screen
check bash -c '[[ $1 == 143 ]] && ! kill -0 "$(cat "$2/uipid")" 2>/dev/null' _ "$status" "$tmp"
kill -KILL "$(cat "$tmp/uipid")" 2>/dev/null || true

desc="its UI answered, then is gone while Hyprland stays: ended at the fourth silence"
state up "up:2 gone"
play lock ui "idle 300" "exit 0"
screen
check bash -c '[[ $1 == 143 ]] && grep -q "its screen did not answer 4 times in a row" "$2/journal" && [[ $(cat "$2/ui.n") == 6 ]]' _ "$status" "$tmp"

desc="an answer after three silences starts the count again: such a UI is left alone"
state up "up:1 gone:3 up:1 gone:3 up:1 gone:3 up"
play lock ui "idle 120" "exit 0"
screen
check bash -c '[[ $1 == 0 && ! -s $2/journal && $(cat "$2/ui.n") -ge 12 ]]' _ "$status" "$tmp"

desc="its UI never comes up while the compositor answers: ended at the compositor's sixth answer"
state bare gone
play lock "idle 300" "exit 0"
screen
check bash -c '[[ $1 == 143 && $(cat "$2/compositor.n") == 6 ]] && grep -q "the login screen hangs (its screen did not come up while its compositor answered 6 times" "$2/journal"' _ "$status" "$tmp"

desc="a slow start is no hang: a UI there at the compositor's sixth answer, and the screen goes on"
state "bare:5 up" "gone:5 up"
play lock ui "idle 80" "exit 0"
screen
check bash -c '[[ $1 == 0 && ! -s $2/journal && $(cat "$2/compositor.n") -ge 8 ]]' _ "$status" "$tmp"

desc="its compositor answered, then does not: ended at the fourth silence"
state "up:2 refuse" up
play lock ui "idle 300" "exit 0"
screen
check bash -c '[[ $1 == 143 && $(cat "$2/compositor.n") == 6 ]] && grep -q "the login screen hangs (its compositor did not answer 4 times in a row" "$2/journal"' _ "$status" "$tmp"

desc="a compositor that never answered is not judged by its silence (the question may not work on this computer)"
state refuse gone
play lock ui "idle 80" "exit 0"
screen
check bash -c '[[ $1 == 0 && ! -s $2/journal && $(cat "$2/compositor.n") -ge 8 ]]' _ "$status" "$tmp"

desc="a UI that never answered is not judged by its silence either, once its layer is there"
state up gone
play lock ui "idle 80" "exit 0"
screen
check bash -c '[[ $1 == 0 && ! -s $2/journal && $(cat "$2/ui.n") -ge 8 ]]' _ "$status" "$tmp"

desc="no instance names this Hyprland: nothing is asked and nothing is judged"
state bare gone
play "idle 30" "exit 0"
screen
check bash -c '[[ $1 == 0 && ! -s $2/journal && ! -s $2/asked ]]' _ "$status" "$tmp"

desc="the lock of another Hyprland is not this one's"
state bare gone
play "idle 30" "exit 0"
: >"$tmp/journal"; : >"$tmp/asked"; rm -rf "$tmp/rt/hypr"; mkdir -p "$tmp/rt/hypr/$sig"; printf '1\nwayland-1\n' >"$tmp/rt/hypr/$sig/hyprland.lock"
run_screen
check bash -c '[[ $1 == 0 && ! -s $2/journal && ! -s $2/asked ]]' _ "$status" "$tmp"

desc="a login screen that ignores SIGTERM gets SIGKILL five seconds later"
state bare gone
play deaf lock "idle 300" "exit 0"
screen
check bash -c '[[ $1 == 137 && $2 -ge 5 ]] && grep -q "the login screen hangs" "$3/journal"' _ "$status" "$took" "$tmp"

desc="the watcher ends with its login screen: none is left once the screen has ended"
state up up
play lock ui "idle 5" "exit 0"
PERIOD=2 screen
sleep 0.5
check bash -c '! pgrep -f "$1 --watch" >/dev/null' _ "$greeter"

desc="a PID that is no longer the login screen's compositor is never signalled"
state bare gone
: >"$tmp/journal"; : >"$tmp/asked"; rm -rf "$tmp/rt/hypr" "$tmp/compositor.n"; mkdir -p "$tmp/rt/hypr/$sig"
sleep 60 &
other=$!
printf '%s\nwayland-1\n' "$other" >"$tmp/rt/hypr/$sig/hyprland.lock"
FAKE_DIR=$tmp FAKE_SIG=$sig XDG_RUNTIME_DIR=$tmp/rt PATH="$tmp/bin:$PATH" GRASSFIELD_GREETER_WATCH_PERIOD=0.2 timeout -k 1 30 bash "$greeter" --watch "$other" >/dev/null 2>&1 || true
check bash -c 'kill -0 "$1" 2>/dev/null && [[ ! -s $2/journal ]] && [[ $(grep -c "^hyprctl" "$2/asked") -ge 6 ]]' _ "$other" "$tmp"
kill "$other" 2>/dev/null || true; wait "$other" 2>/dev/null || true

desc="--watch without a PID does nothing"
check bash -c '! bash "$1" --watch "" 2>/dev/null && ! bash "$1" --watch "1; id" 2>/dev/null' _ "$greeter"

# The bounds leave room for three starts in the 300 s of the fallback to Omarchy's login screen (grassfield-greetd-start:
# WINDOW): a hang costs MISSES looks, each the period and up to 9 s for a question that is not answered, then 5 s to end;
# 30 s are counted for each start's own checks.
desc="the installed bounds: two login screens ended for a hang, and a third start, fit in the fallback's window"
check bash -c '
  p=$(sed -n "s/^WATCH_PERIOD=\([0-9]*\)$/\1/p" "$1"); f=$(sed -n "s/^WATCH_FIRST=\([0-9]*\)$/\1/p" "$1"); m=$(sed -n "s/^WATCH_MISSES=\([0-9]*\)$/\1/p" "$1")
  w=$(sed -n "s/^WINDOW=\([0-9]*\)$/\1/p" "$2")
  [[ -n $p && -n $f && -n $m && -n $w ]] && (( 2 * (m * (p + 9) + 5 + 30) < w && 2 * (f * p + 5 + 30) < w && p * m >= 60 && m >= 3 ))' _ "$greeter" "$root/packaging/greetd/grassfield-greetd-start"
desc="outside a development process the period's hook is not read (greetd's greeter never has it)"
check bash -c 'grep -q "unset GRASSFIELD_GREETER_ROOT GRASSFIELD_GREETER_DRY_RUN GRASSFIELD_GREETER_OUTPUT GRASSFIELD_GREETER_WATCH_PERIOD GRASSFIELD_DEV" "$1"' _ "$greeter"
desc="the watcher looks for the UI as the login screen starts it: a quickshell, whose layer is grassfield-greeter"
check bash -c 'grep -q "hl.exec_cmd(\"quickshell --path /usr/share/grassfield/greeter/ui/shell.qml;" "$1/greeter.lua" && grep -q "WlrLayershell.namespace: \"grassfield-greeter\"" "$1/ui/GreeterScreen.qml" && grep -q "pgrep -u \"\$uid\" -x quickshell" "$1/greeter" && grep -qF "== *grassfield-greeter* ]]" "$1/greeter"' _ "$root/packaging/greetd"
desc="the login screen's UI still writes no file (the watcher asks; tests/ci/greeter_ui.py)"
check python3 -I "$root/tests/ci/greeter_ui.py"

exit $fail
