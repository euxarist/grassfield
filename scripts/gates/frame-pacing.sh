#!/usr/bin/env bash
# Gate P3: frame pacing while the pointer sweeps the Dock (the hover veil, lot 3), the Overview and Apps open and close, the desktop
# changes, a window sprouts from the Dock and a window is resized (ADR-0006 as amended on 2026-11-19: at least 95 % of the frames within
# 1.2 refresh periods of the previous one, the output's own rate, Balanced profile; 99 % for the signature gestures, below).
#
#   scripts/gates/frame-pacing.sh [--nested | --real | --proxy] [--output NAME] [--out DIR] [--hand-seconds S]
#                                 [dock|overview|apps|desktop-switch|sprout|resize|all] [N]
#     N = repetitions, default 20 (the gate's count)
#     --nested  (default) this tree's NESTED session, started or reused through tests/visual/lib.sh: the Dock swept N times
#               by the scripted pointer (the horizon line form: the veil rises behind each icon), the Overview and Apps opened and closed N times through the dev
#               IPC. Judged on nested terms: "NESTED, NOT VERIFIED" (exit 2) or "NESTED FAIL" (exit 1, indicative); the
#               nested output is paced by its host compositor, so it is never a PASS.
#     --real    the owner's REAL session (this terminal's WAYLAND_DISPLAY; run by the owner, bare). The Overview and Apps
#               are opened and closed N times through the running grassfield-shell's IPC (`qs ipc --pid`), on the focused
#               display; the Dock is swept, and a window resized, BY HAND for 10 s each when the script asks (Dock form: Horizon
#               line in Settings). The only mode that can PASS (exit 0).
#     --proxy   the former L1 proxy, kept as the fallback where the probe cannot run: the nested shell's render-thread time
#               (GRASSFIELD_RENDER_TIMING=1, "frame rendered in R ms" lines of .dev/shell.log), never a PASS. --nested falls
#               back to it by itself when the probe cannot be built or the compositor lacks wp_presentation.
#     --output  the output the probe's surface goes on (wl_output name; nested default GF-REF, real default the focused one)
#     --out DIR where the records go (default .dev/gates/frame-pacing; the probe is built into DIR/tools then, else .dev/tools)
#     --hand-seconds S  how long each gesture made by hand lasts (--real; default 10, the gate's)
#
# The three gestures the compositor draws (docs/testing/gates.md, row P3s) use one window of the harness's own, opened by a program
# that already runs (tests/tools/presentprobe/gesturewindow.c), so no application's start is in the frames:
#   desktop-switch  the shell's own keys' path (`desktops go next`, then `previous`), N times, from a desktop with that window on it. It
#                   ends where it started. A switch that did not happen, or Reduce Motion (a fade, not the slide), is INCONCLUSIVE.
#   sprout          the launch is announced to the plugin as the Dock announces it (hl.plugin.grassfield.sprout, a tile at the bottom
#                   centre of the display), then the window opens; N times, only the opening is judged. Without the plugin's feature
#                   "sprout" it is INCONCLUSIVE: the window would only fade in.
#   resize          the window dragged by its edge: by hand in --real, by the scripted pointer in --nested (N times). Its title is
#                   too long for its bar, so it is drawn again at every width (GF-RQ-206). A window that was not being resized for
#                   most of the time is INCONCLUSIVE.
# --proxy does not see them (the compositor draws them, not the shell's render thread): INCONCLUSIVE.
#
# The probe (tests/tools/presentprobe, built into .dev/tools/) is a 1x1, almost transparent overlay layer surface with an
# empty input region that commits on every frame callback and records the wp_presentation feedback of every commit: when it
# reached the screen, the refresh period, the vblank counter. The compositor presents every surface of an output in the same
# frame, so a frame the shell's animation makes it miss is missed by the probe too. The harness marks each request
# ("<label> <realtime_ns> <window_ms>"); scripts/gates/frame_pacing.py judges the frames in each window against the
# output's own refresh rate (60, 120, 144, 240 Hz ...) and prints the share on time, p50/p95/p99, the worst stall and the
# missed frames. Windows: from the request to the request + 250 ms (the qs ipc process and the shell's reaction) + the
# animation's token duration (ui/tokens/tokens.json: Overview and a desktop switch motion.slow, Apps motion.normal) + 100 ms of
# settle; Sprout: from the window's opening, motion.sproutDuration + 100 ms (no IPC process to wait for); the Dock and a resize: the
# whole movement + motion.fast. The Overview, a desktop switch, Sprout and a resize are signature gestures (owner decision Q-57, gate
# row P3s): the judge holds them to 99 % on time, the Dock and Apps to P3's 95 %.
# Measured twice (owner decision Q-164): on mains in Balanced, and on battery in Low Power Mode. The power is printed, read at the
# start and at the end of each surface; the script does not change it. The thresholds are the same on both (Q-166); any other power, or one
# that changed, gives the numbers and NO VERDICT (exit 2).
# Output: .dev/gates/frame-pacing/<surface>.<timestamp>.{presented,presented.err,marks} (or .log for the proxy).
# Exit: 0 PASS (--real only), 1 any FAIL (indicative in nested and proxy modes), 2 otherwise (not verified, too few frames,
# the probe itself too late, an environment error).
set -uo pipefail
here=$(cd "$(dirname "$0")" && pwd)
root=$(git -C "$here" rev-parse --show-toplevel) || exit 2
# shellcheck source=lib.sh
. "$here/lib.sh"

mode=nested output="" what="" n="" hand_s=10 out=$root/.dev/gates/frame-pacing tools=$root/.dev/tools
while (($#)); do
  case $1 in
    --nested) mode=nested ;;
    --real) mode=real ;;
    --proxy) mode=proxy ;;
    --output) [[ -n ${2:-} ]] || { echo "frame-pacing: --output needs a name" >&2; exit 2; }; output=$2; shift ;;
    --out) [[ -n ${2:-} ]] || { echo "frame-pacing: --out needs a directory" >&2; exit 2; }; out=$2 tools=$2/tools; shift ;;
    --hand-seconds) [[ ${2:-} =~ ^[1-9][0-9]?$ ]] || { echo "frame-pacing: --hand-seconds needs 1 to 99" >&2; exit 2; }; hand_s=$2; shift ;;
    -h | --help) sed -n '2,/^set -uo/p' "$0" | sed '$d;s/^# \{0,1\}//'; exit 0 ;;
    -*) echo "frame-pacing: unknown option $1 (--help)" >&2; exit 2 ;;
    *) if [[ -z $what ]]; then what=$1; elif [[ -z $n ]]; then n=$1; else echo "frame-pacing: too many arguments" >&2; exit 2; fi ;;
  esac
  shift
done
what=${what:-all}
n=${n:-20}
[[ $what =~ ^(dock|overview|apps|desktop-switch|sprout|resize|all)$ ]] \
  || { echo "usage: frame-pacing.sh [--nested|--real|--proxy] [--output NAME] [--out DIR] [--hand-seconds S] [dock|overview|apps|desktop-switch|sprout|resize|all] [N]" >&2; exit 2; }
wants() { [[ $what == "$1" || $what == all ]]; } # <surface>
[[ $n =~ ^[1-9][0-9]*$ ]] || { echo "frame-pacing: N is a positive integer" >&2; exit 2; }
mkdir -p "$out" || exit 2
stamp=$(date +%Y%m%d-%H%M%S)
judge=$root/scripts/gates/frame_pacing.py

rc=0
worst() { (($1 == 1)) && rc=1; (($1 == 2 && rc == 0)) && rc=2; return 0; }
tok() { python3 -I -c 'import json, sys; print(json.load(open(sys.argv[1]))["motion"][sys.argv[2]]["value"])' "$root/ui/tokens/tokens.json" "$1"; }
request_ms=250 settle_ms=100
overview_ms=$((request_ms + $(tok slow) + settle_ms))
apps_ms=$((request_ms + $(tok normal) + settle_ms))
switch_ms=$((request_ms + $(tok slow) + settle_ms))
sprout_ms=$(($(tok sproutDuration) + settle_ms))
fast_ms=$(tok fast)
now_ns() { date +%s%N; }
mark() { echo "$1 $(now_ns) $2" >>"$marks"; } # <label> <window_ms>

power0=$(gate_power)
echo "P3 ($mode): $(gate_power_text "$power0"); commit $(git -C "$root" rev-parse --short HEAD)"

# --- the probe ---------------------------------------------------------------------------------------------------------------
probe_bin=""
if [[ $mode != proxy ]]; then
  if ! probe_bin=$("$root/tests/tools/presentprobe/build.sh" "$tools" 2>"$out/build.$stamp.err"); then
    if [[ $mode == real ]]; then
      echo "P3: INCONCLUSIVE: the probe did not build ($(tail -n 1 "$out/build.$stamp.err")): wayland-scanner, wayland-protocols, a C compiler"
      exit 2
    fi
    echo "P3: the probe did not build ($(tail -n 1 "$out/build.$stamp.err")): falling back to the render-thread proxy"
    exec "$0" --proxy --out "$out" "$what" "$n"
  fi
elif [[ $what =~ ^(desktop-switch|sprout|resize)$ ]]; then
  echo "P3 $what: INCONCLUSIVE: the compositor draws it, so the shell's render-thread time says nothing of it (--nested or --real, with the probe)"
  exit 2
fi
probe_pid=""
probe_real="" # --real: the probe may connect to the owner's own socket (it refuses wayland-1 otherwise)
[[ $mode == real ]] && probe_real=1
stop_probe() { if [[ -n $probe_pid ]]; then kill -INT "$probe_pid" 2>/dev/null; wait "$probe_pid" 2>/dev/null || true; fi; probe_pid=""; }
trap 'stop_probe; end_gesture' EXIT
# start_probe <record> <command prefix...>: starts the probe, waits for its first presented frame (5 s). 1 when it ended or
# never presented (the reason is in <record>.err).
start_probe() {
  local rec=$1 i
  shift
  "$@" "$probe_bin" --seconds 0 ${output:+--output "$output"} ${probe_real:+--real} >"$rec" 2>"$rec.err" &
  probe_pid=$!
  for i in $(seq 1 50); do
    grep -q '^p ' "$rec" 2>/dev/null && return 0
    kill -0 "$probe_pid" 2>/dev/null || break
    sleep 0.1
  done
  stop_probe
  return 1
}
# judge_surface: a gesture that was not played as asked (`unplayed`, set by its round) has no verdict: frames in which nothing moved are
# all on time.
judge_surface() { # <surface> <session>
  local why
  if [[ -n $unplayed ]]; then
    echo "P3 $1: INCONCLUSIVE: $unplayed"
    return 2
  fi
  why=$(gate_no_verdict "$power0" "$(gate_power)")
  python3 -I "$judge" --presented "$out/$1.$stamp.presented" --marks "$out/$1.$stamp.marks" --surface "$1 (n=$n)" --session "$2" ${why:+--no-verdict "$why"}
}

# --- the gestures the compositor draws (row P3s) --------------------------------------------------------------------------------
# Both modes play the same rounds; each defines `ipc` (the shell), `compositor` (hyprctl of that session, never another) and
# `spawn_window` (starts gesturewindow with its output in "$1").
win_id=gf-gesture-window win_pid="" win_rec="" win_bin="" unplayed="" home_desktop=""
stop_window() { if [[ -n $win_pid ]]; then kill -TERM "$win_pid" 2>/dev/null; wait "$win_pid" 2>/dev/null || true; fi; win_pid=""; }
# window_said <word> <count>: waits (3 s) until the window's program has printed that word so many times.
window_said() {
  local i
  for i in $(seq 1 60); do
    (($(grep -c "^$1\b" "$win_rec" 2>/dev/null) >= $2)) && return 0
    kill -0 "$win_pid" 2>/dev/null || return 1
    sleep 0.05
  done
  return 1
}
window_count() { grep -c "^$1\b" "$win_rec" 2>/dev/null; }
window_open() { local had; had=$(window_count open); kill -USR1 "$win_pid" 2>/dev/null && window_said open $((had + 1)); }
window_close() { local had; had=$(window_count closed); kill -USR2 "$win_pid" 2>/dev/null && window_said closed $((had + 1)); }
start_window() { # <surface>: the program only, no window yet
  win_rec=$out/$1.$stamp.window
  if [[ -z $win_bin ]] && ! win_bin=$("$root/tests/tools/presentprobe/build.sh" "$tools" gesturewindow 2>"$out/build.$stamp.err"); then
    unplayed="the gate's window did not build ($(tail -n 1 "$out/build.$stamp.err"))"
    return 1
  fi
  spawn_window "$win_rec" # sets win_pid
  window_said ready 1 && return 0
  unplayed="the gate's window did not start ($(tail -n 1 "$win_rec.err" 2>/dev/null))"
  return 1
}
active_desktop() { compositor activeworkspace -j 2>/dev/null | jq -r '.id // empty' 2>/dev/null; }
# Interrupted between two switches: the desktop the measurement started from comes back.
back_to_desktop() {
  [[ -n $home_desktop && $(active_desktop) != "$home_desktop" ]] && compositor dispatch "hl.dsp.focus({ workspace = '$home_desktop' })" >/dev/null 2>&1
  home_desktop=""
}
end_gesture() { stop_window; back_to_desktop; }
# What must be true before a gesture is played, else the reason in `unplayed`.
ready_for() { # <surface>
  local style box
  unplayed=""
  command -v jq >/dev/null || { unplayed="jq is not installed"; return 1; }
  home_desktop=$(active_desktop)
  [[ $home_desktop =~ ^[1-9][0-9]*$ ]] || { home_desktop="" unplayed="the compositor does not say which desktop is shown (hyprctl activeworkspace)"; return 1; }
  case $1 in
    desktop-switch)
      style=$(compositor animations -j 2>/dev/null | jq -r '.[0][] | select(.name == "workspaces") | if .enabled then .style else "off" end' 2>/dev/null | head -n 1)
      [[ $style == slide* ]] || { unplayed="a desktop switch does not slide here (${style:-unknown}): turn Reduce Motion off for the measurement"; return 1; }
      ;;
    sprout)
      compositor -j grassfield 2>/dev/null | jq -e '.features | index("sprout")' >/dev/null 2>&1 \
        || { unplayed="the compositor plugin does not offer \"sprout\": a window would only fade in"; return 1; }
      # A tile of 48 at the bottom centre of the focused display, in layout coordinates: where the Dock's tiles are.
      box=$(compositor monitors -j 2>/dev/null | jq -r '.[] | select(.focused) | (if (.transform % 2) == 1 then [.height, .width] else [.width, .height] end) as [$w, $h]
        | "\((.x + $w / .scale / 2 - 24) | round), \((.y + $h / .scale - 56) | round), 48, 48"' 2>/dev/null | head -n 1)
      [[ $box =~ ^-?[0-9]+,\ -?[0-9]+,\ 48,\ 48$ ]] || { unplayed="the compositor does not say where the focused display is (hyprctl monitors)"; return 1; }
      tile=$box
      ;;
  esac
  start_window "$1" || return 1
  [[ $1 == sprout ]] && return 0
  window_open || { unplayed="the gate's window did not open"; return 1; }
  sleep 1
}
switch_to() { # <next|previous>
  local from
  from=$(active_desktop)
  sleep 0.1
  mark desktop-switch "$switch_ms"
  ipc desktops go "$1"
  sleep 1
  [[ $(active_desktop) != "$from" ]] || unplayed="the desktop did not change (desktops go $1): the session is locked, or an application is in full screen"
}
switch_round() { switch_to next; switch_to previous; }
sprout_round() {
  compositor dispatch "hl.plugin.grassfield.sprout(\"$win_id\", $tile)" >/dev/null 2>&1
  mark sprout "$sprout_ms"
  window_open || unplayed="the gate's window did not open"
  sleep 0.8
  window_close || unplayed="the gate's window did not close"
  sleep 0.6
}
# resized_for <from_ns> <window_ms>: the share (%) of the tenths of a second in which the window took a new size.
resized_for() { awk -v from="$1" -v ms="$2" '$1 == "size" && $2 >= from && $2 < from + ms * 1e6 { seen[int(($2 - from) / 1e8)] = 1 } END { for (i in seen) n++; print int(100 * n / (ms / 100)) }' "$win_rec"; }

# --- the owner's real session ------------------------------------------------------------------------------------------------
if [[ $mode == real ]]; then
  [[ -n ${WAYLAND_DISPLAY:-} ]] || { echo "P3: INCONCLUSIVE: no WAYLAND_DISPLAY (run --real in a terminal of the Grassfield session)"; exit 2; }
  pid=$(systemctl --user show -p MainPID --value grassfield-shell.service 2>/dev/null)
  [[ $pid =~ ^[1-9][0-9]*$ ]] || pid=$(pgrep -u "$(id -u)" -f -- '^/usr/bin/qs -n -p /usr/share/grassfield/shell$' 2>/dev/null | head -n 1)
  [[ $pid =~ ^[1-9][0-9]*$ ]] || { echo "P3: INCONCLUSIVE: no running grassfield-shell (grassfield-shell.service MainPID)"; exit 2; }
  ipc() { qs ipc --pid "$pid" call "$@" >/dev/null; }
  compositor() { hyprctl "$@"; }
  spawn_window() { "$win_bin" --real >"$1" 2>"$1.err" & win_pid=$!; }
  echo "P3: the real session ($WAYLAND_DISPLAY, grassfield-shell pid $pid), $what: $n times each; keep the pointer and keyboard still until asked"
  real_surface() { # <surface> <function>
    local rec=$out/$1.$stamp.presented
    marks=$out/$1.$stamp.marks
    : >"$marks"
    unplayed=""
    if [[ $1 =~ ^(desktop-switch|sprout|resize)$ ]] && ! ready_for "$1"; then
      end_gesture
      judge_surface "$1" real || worst $?
      return
    fi
    if ! start_probe "$rec" env; then
      end_gesture
      echo "P3 $1: INCONCLUSIVE: the probe could not measure ($(tail -n 1 "$rec.err" 2>/dev/null)): the compositor needs wp_presentation and wlr-layer-shell"
      worst 2
      return
    fi
    "$2"
    sleep 0.3
    stop_probe
    end_gesture
    judge_surface "$1" real || worst $?
  }
  overview_real() { local i; for i in $(seq 1 "$n"); do mark open "$overview_ms"; ipc overview open; sleep 1.2; mark close "$overview_ms"; ipc overview close; sleep 1; done; }
  apps_real() { local i; for i in $(seq 1 "$n"); do mark open "$apps_ms"; ipc apps open; sleep 1.2; mark close "$apps_ms"; ipc apps close; sleep 1; done; }
  switch_real() { local i; for i in $(seq 1 "$n"); do switch_round; done; }
  sprout_real() { local i; for i in $(seq 1 "$n"); do sprout_round; done; }
  by_hand() { # <mark's label> <countdown>
    local i
    for i in $(seq "$2" -1 1); do echo "  $i"; sleep 1; done
    echo "  GO"
    mark "$1" $((hand_s * 1000))
    sleep "$hand_s"
    echo "  stop"
  }
  dock_real() {
    echo "P3 dock: with the Dock form on Horizon line, sweep the pointer slowly along the Dock and back, for $hand_s s from GO"
    by_hand sweep 3
  }
  resize_real() {
    local share
    echo "P3 resize: take the right edge of the grey window \"Grassfield gate window\", hold the button, and from GO move it left and right without a pause for $hand_s s"
    by_hand resize 5
    share=$(resized_for "$(awk '$1 == "resize" { print $2 }' "$marks")" $((hand_s * 1000)))
    ((share >= 70)) || unplayed="the window was being resized for $share % of the time (70 % needed): again, without a pause"
  }
  if wants overview; then real_surface overview overview_real; fi
  if wants apps; then real_surface apps apps_real; fi
  if wants desktop-switch; then real_surface desktop-switch switch_real; fi
  if wants sprout; then real_surface sprout sprout_real; fi
  if wants dock; then real_surface dock dock_real; fi
  if wants resize; then real_surface resize resize_real; fi
  echo "P3: records in $out (*.$stamp.*)"
  exit "$rc"
fi

# --- the nested session (the probe, or the proxy) ----------------------------------------------------------------------------
source "$root/tests/visual/lib.sh"
[[ $mode == proxy ]] && export GRASSFIELD_RENDER_TIMING=1
vs_session en
vs_reset dark 0.25
vs_ipc controlcenter reduceMotion false >/dev/null
output=${output:-$VS_OUTPUT}
ipc() { vs_ipc "$@" >/dev/null; }
compositor() { "$VS_ROOT/scripts/nestctl" "$@"; }
# Like vs_spawn (the nested socket only, an isolated environment) but with the output kept.
spawn_window() {
  "$VS_ROOT/scripts/dev/isolated.sh" --name gesturewindow -- env WAYLAND_DISPLAY="$(vs_nested_wayland)" "$win_bin" >"$1" 2>"$1.err" &
  win_pid=$!
  vs_track "$win_pid"
}

dock_once() {
  local args=() x t0
  for x in $(seq 700 20 1220); do args+=(abs "$x" 1045 sleep 30); done
  t0=$(now_ns)
  vs_pointer "${args[@]}" >/dev/null
  # The sweep's own length (the pointer tool's pace) + the Dock's settle: the window starts at the sweep's start.
  [[ -n ${marks:-} ]] && echo "sweep $t0 $((($(now_ns) - t0) / 1000000 + fast_ms))" >>"$marks"
  vs_pointer abs 960 600 sleep 400 >/dev/null
}
overview_once() {
  [[ -n ${marks:-} ]] && mark open "$overview_ms"
  vs_ipc overview open >/dev/null; vs_sleep 1.2
  [[ -n ${marks:-} ]] && mark close "$overview_ms"
  vs_ipc overview close >/dev/null; vs_sleep 1
}
apps_once() {
  [[ -n ${marks:-} ]] && mark open "$apps_ms"
  vs_ipc apps open >/dev/null; vs_sleep 1.2
  [[ -n ${marks:-} ]] && mark close "$apps_ms"
  vs_ipc apps close >/dev/null; vs_sleep 1
}
# The window's right border, 40 px below its top and 2 px outside it (Hyprland's own border grab area, as in
# tests/visual/presented-frames.sh), dragged 200 px out, 400 back, 200 out with the button held.
resize_round() {
  local ox oy x y w h t0 ms share
  read -r ox oy < <(compositor monitors -j | jq -r --arg o "$output" '.[] | select(.name == $o) | "\(.x) \(.y)"')
  read -r x y w h < <(compositor clients -j | jq -r --arg c "$win_id" '[.[] | select(.class == $c)][0] | "\(.at[0]) \(.at[1]) \(.size[0]) \(.size[1])"')
  [[ ${ox:-} =~ ^-?[0-9]+$ && ${h:-} =~ ^[0-9]+$ ]] || { unplayed="the compositor does not say where the gate's window is"; return; }
  x=$((x + w + 2 - ox)) y=$((y + 40 - oy))
  vs_pointer abs "$x" "$y" sleep 300 >/dev/null
  t0=$(now_ns)
  vs_pointer down drag $((x + 200)) "$y" drag $((x - 200)) "$y" drag "$x" "$y" up >/dev/null
  ms=$((($(now_ns) - t0) / 1000000 + fast_ms))
  echo "resize $t0 $ms" >>"$marks"
  vs_park
  sleep 0.5
  share=$(resized_for "$t0" "$ms")
  ((share >= 40)) || unplayed="the window was being resized for $share % of a drag (40 % needed)"
}

run_surface() { # <surface> <function exercising it once>
  local surface=$1 fn=$2 m0 i rec
  unplayed=""
  if [[ $mode == proxy ]]; then
    marks=""
    m0=$(wc -l <"$VS_DEV/shell.log")
    for i in $(seq 1 "$n"); do "$fn"; done
    tail -n +"$((m0 + 1))" "$VS_DEV/shell.log" >"$out/$surface.$stamp.log"
    python3 -I "$judge" --surface "$surface (n=$n)" "$out/$surface.$stamp.log"
    return
  fi
  rec=$out/$surface.$stamp.presented
  marks=$out/$surface.$stamp.marks
  : >"$marks"
  if [[ $surface =~ ^(desktop-switch|sprout|resize)$ ]] && ! ready_for "$surface"; then
    end_gesture
    judge_surface "$surface" nested
    return
  fi
  # Like vs_spawn (the nested socket only, an isolated environment) but with the output kept.
  if ! start_probe "$rec" "$VS_ROOT/scripts/dev/isolated.sh" --name presentprobe -- env WAYLAND_DISPLAY="$(vs_nested_wayland)"; then
    end_gesture
    echo "P3 $surface: the probe could not measure ($(tail -n 1 "$rec.err" 2>/dev/null)); this surface falls back to the proxy: scripts/gates/frame-pacing.sh --proxy $surface $n"
    return 2
  fi
  vs_track "$probe_pid"
  for i in $(seq 1 "$n"); do "$fn"; done
  sleep 0.3
  stop_probe
  end_gesture
  judge_surface "$surface" nested
}

vs_ipc dock form horizon >/dev/null
vs_park
vs_sleep 1.5
if wants dock; then run_surface dock dock_once || worst $?; fi
if wants overview; then run_surface overview overview_once || worst $?; fi
if wants apps; then run_surface apps apps_once || worst $?; fi
if [[ $mode == proxy ]]; then
  [[ $what != all ]] || { echo "P3 desktop-switch, sprout, resize: INCONCLUSIVE: the compositor draws them, the proxy does not see them"; worst 2; }
else
  if wants desktop-switch; then run_surface desktop-switch switch_round || worst $?; fi
  if wants sprout; then run_surface sprout sprout_round || worst $?; fi
  if wants resize; then run_surface resize resize_round || worst $?; fi
fi
vs_park
echo "P3: records in $out (*.$stamp.*)"
exit "$rc"
