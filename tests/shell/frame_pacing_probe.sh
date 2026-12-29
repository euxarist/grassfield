#!/usr/bin/env bash
# Gate P3 from presentation timestamps, offline (ADR-0006 as amended on 2026-11-19): the judge scripts/gates/frame_pacing.py
# on recorded probe runs, and the probe tests/tools/presentprobe itself (its build, its refusals and, when a weston is
# installed, a live run against a private headless weston, with the harness's gestures played on it). No session: never the owner's
# compositor.
#
# The records of tests/fixtures/frame-pacing/ are real runs of the probe (2026-11-19, the audit's Arch chroot, a loaded 4-core
# machine) against a headless Weston 15 (pixman, kiosk shell, --refresh-rate in mHz; Weston has no layer-shell, so the probe
# fell back to its toplevel):
#   weston-60.txt                   60 Hz, nothing done to it
#   weston-144.txt                  143.856 Hz (a 144 Hz panel's real mode), nothing done to it
#   weston-120-compositor-stops.*   120 Hz, the COMPOSITOR stopped (SIGSTOP) 40 ms about every 0.5 s; .marks: a 250 ms window
#                                   from 50 ms before each stop
#   weston-240-compositor-stops.txt 240 Hz, the compositor stopped 25 ms about every 0.5 s
#   weston-60-probe-stops.*         60 Hz, the PROBE stopped 50 ms about every 0.45 s: its own lateness, which the judge
#                                   must leave out (and call the run inconclusive when it is more than 5 % of the frames)
#   weston-60-signature.marks       weston-60.txt cut in two windows (owner decision Q-57, gate row P3s): "apps" over frames
#                                   0 to 60 (98.3 % on time: above P3's 95 %, below P3s' 99 %), "sprout" over 61 to 92 (100 %)
# The three gestures the compositor draws, 2026-12-28: played by the harness itself (scripts/gates/frame-pacing.sh --real, its own
# marks) on a private headless sway 1.12 (pixman, 1280x720 at 60 Hz, layer-shell, so the probe is its 1x1 layer), with stand-ins for the
# shell and the plugin and a scripted pointer for the hand. They are references for the judge and the windows, NOT measurements of
# Grassfield: sway has no animation and no plugin.
#   sway-60-desktop-switch.*        3 round trips between two desktops
#   sway-60-sprout.*                5 openings of the gate's window
#   sway-60-resize.*                the window's edge dragged left and right for 3 s
#   sway-60-sprout-stops.*          the same openings, the COMPOSITOR stopped (SIGSTOP) 60 ms in each
set -uo pipefail
root=$(git -C "$(dirname "$0")" rev-parse --show-toplevel)
fx=$root/tests/fixtures/frame-pacing
judge=$root/scripts/gates/frame_pacing.py
work=$(mktemp -d)
wpid=""
cleanup() { [[ -n $wpid ]] && kill "$wpid" 2>/dev/null; rm -rf "$work"; }
trap cleanup EXIT
fails=0
expect() { # <name> <got> <want>
  if [[ $2 == "$3" ]]; then echo "  ok   $1"; else echo "  FAIL $1: got '$2', want '$3'"; fails=$((fails + 1)); fi
}
# run <args...>: the judge's last line, and its exit code in $rc
run() { out=$(python3 -I "$judge" "$@" 2>&1); rc=$?; last=${out##*$'\n'}; }
has() { [[ $1 == *"$2"* ]] && echo yes || echo "no: $1"; }

python3 -I "$judge" --selftest || fails=$((fails + 1))

# The recorded runs, judged on the real session's terms (the only ones that can PASS).
run --presented "$fx/weston-60.txt" --surface w60 --session real
expect "60 Hz: PASS (exit 0)" "$rc" 0
expect "60 Hz: the period comes from the feedback" "$(has "$out" "refresh 60.00 Hz, period 16.667 ms from the presentation feedback")" yes
expect "60 Hz: 116 of 119 on time within 20 ms, nothing missed" "$(has "$last" "PASS: 116/119 frames on time (<= 1.2 periods = 20.00 ms) = 97.5 %")" yes
expect "60 Hz: the percentiles and the worst stall are printed" "$(has "$last" "p50 16.67 ms, p95 19.13 ms, p99 21.78 ms, worst stall 23.18 ms (1.4 periods), 0 missed")" yes
run --presented "$fx/weston-60.txt" --surface w60 --session nested
expect "60 Hz, nested: never a pass (exit 2, NOT VERIFIED)" "$rc:$(has "$last" "NESTED, NOT VERIFIED")" 2:yes

run --presented "$fx/weston-144.txt" --surface w144 --session real
expect "144 Hz: the real mode 143.86 Hz, named as 144" "$(has "$out" "refresh 143.86 Hz (~144 Hz), period 6.951 ms")" yes
expect "144 Hz: budget 8.34 ms; 89.7 % on time: FAIL" "$rc:$(has "$last" "244/272 frames on time (<= 1.2 periods = 8.34 ms) = 89.7 %")" 1:yes
expect "144 Hz: 18 missed, the probe's one late frame left out" "$(has "$last" "18 missed; 1 late frame of the probe's own left out")" yes

run --presented "$fx/weston-120-compositor-stops.txt" --surface w120 --session real
expect "120 Hz with compositor stops: FAIL" "$rc" 1
expect "120 Hz: the stops are the worst stall (84 ms, 10 periods) and 25 missed" "$(has "$last" "worst stall 84.32 ms (10.1 periods), 25 missed")" yes
expect "120 Hz: no frame is blamed on the probe" "$(has "$last" "late frame")" "no: $last"
run --presented "$fx/weston-120-compositor-stops.txt" --marks "$fx/weston-120-compositor-stops.marks" --surface w120 --session real --min-frames 10
expect "120 Hz, windows over the stops: per-label lines" "$(has "$out" "stall1 (2 windows): 24/30 frames on time")" yes
expect "120 Hz, windows over the stops: 36/47 = 76.6 %, 20 missed, FAIL" "$rc:$(has "$last" "36/47 frames on time (<= 1.2 periods = 10.00 ms) = 76.6 %")" 1:yes

run --presented "$fx/weston-240-compositor-stops.txt" --surface w240 --session real
expect "240 Hz with compositor stops: budget 5 ms, FAIL" "$rc:$(has "$last" "341/387 frames on time (<= 1.2 periods = 5.00 ms) = 88.1 %")" 1:yes
# The same record judged as if the output ran at 60 Hz passes: the budget follows the output's rate (the old fixed
# 16.7 ms threshold would have called this 240 Hz run smooth).
run --presented "$fx/weston-240-compositor-stops.txt" --surface w240 --session real --refresh-hz 60
expect "the 240 Hz record against a 60 Hz budget passes (the threshold is refresh-relative)" "$rc:$(has "$last" "393/397")" 0:yes

run --presented "$fx/weston-60-probe-stops.txt" --surface probe --session real
expect "probe stops: its 3 late frames are left out, not counted as misses" "$rc:$(has "$last" "0 missed; 3 late frames of the probe's own left out")" 0:yes
run --presented "$fx/weston-60-probe-stops.txt" --marks "$fx/weston-60-probe-stops.marks" --surface probe --session real --min-frames 10
expect "probe stops in the windows: the probe was late on 3 of 32: INCONCLUSIVE" "$rc:$(has "$last" "INCONCLUSIVE: the probe itself was late on 3 of 32 frames")" 2:yes

# Two thresholds (owner decision Q-57): a signature gesture (the Overview, a desktop switch, Sprout, a window resize) needs
# 99 % on time, the rest P3's 95 %. The same 60 Hz record (97.5 %) passes as Apps and fails as the Overview.
run --presented "$fx/weston-60.txt" --surface "apps (n=2)" --session real
expect "97.5 % as Apps: PASS at 95 %" "$rc:$(has "$last" "(needs >= 95 % and 100 frames)")" 0:yes
run --presented "$fx/weston-60.txt" --surface "overview (n=2)" --session real
expect "97.5 % as the Overview: FAIL at 99 %" "$rc:$(has "$last" "(needs >= 99 % (signature gesture, Q-57) and 100 frames)")" 1:yes
run --presented "$fx/weston-60.txt" --surface "overview (n=2)" --session real --signature-share 97
expect "--signature-share moves the signature threshold" "$rc" 0
# One record, both classes: the "apps" window (98.3 %) at 95 %, the "sprout" window (100 %) at 99 %: each passes.
run --presented "$fx/weston-60.txt" --marks "$fx/weston-60-signature.marks" --surface mixed --session real --min-frames 10
expect "mixed windows: each class at its own share: PASS" "$rc:$(has "$last" "(needs >= 99 % on the signature gestures, >= 95 % on the rest, and 10 frames)")" 0:yes
expect "mixed windows: the signature class judged at 99 %" "$(has "$out" "signature gestures (needs >= 99 %): 31/31 frames on time")" yes
expect "mixed windows: the rest judged at 95 %" "$(has "$out" "the rest (needs >= 95 %): 59/60 frames on time")" yes
# The 98.3 % window renamed a desktop switch: now a signature gesture below 99 %, the record fails.
sed 's/^apps /desktop-switch /' "$fx/weston-60-signature.marks" >"$work/switch.marks"
run --presented "$fx/weston-60.txt" --marks "$work/switch.marks" --surface mixed --session real --min-frames 10
expect "a desktop switch at 98.3 %: FAIL at 99 %" "$rc:$(has "$last" "(needs >= 99 % (signature gesture, Q-57) and 10 frames)")" 1:yes
run --presented "$fx/weston-60.txt" --marks "$work/switch.marks" --surface mixed --session nested --min-frames 10
expect "the same in the nested session: an indicative fail" "$rc:$(has "$last" "NESTED FAIL")" 1:yes

# The three gestures the compositor draws, from the harness's own records and marks.
gesture() { run --presented "$fx/sway-60-$1.txt" --marks "$fx/sway-60-$1.marks" --surface "${1%-stops}" --session real "${@:2}"; } # <record> [judge's options]
gesture desktop-switch
expect "a desktop switch, 3 times there and back: PASS at 99 %" "$rc:$(has "$last" "PASS: 254/254 frames on time")$(has "$last" "(needs >= 99 % (signature gesture, Q-57)")" 0:yesyes
expect "a desktop switch: six windows" "$(has "$out" "desktop-switch (6 windows)")" yes
gesture sprout
expect "Sprout, 5 openings: PASS at 99 %" "$rc:$(has "$out" "sprout (5 windows): 134/134 frames on time")" 0:yes
gesture resize
expect "a resize of 3 s: PASS at 99 %" "$rc:$(has "$out" "resize (1 window): 179/179 frames on time")" 0:yes
# One stall per opening: 95.7 % of the frames are on time, which P3 would take; P3s does not.
gesture sprout-stops
expect "Sprout with one stall per opening: FAIL at 99 %" "$rc:$(has "$last" "112/117 frames on time (<= 1.2 periods = 20.00 ms) = 95.7 %")" 1:yes
expect "Sprout with one stall per opening: the stall is printed" "$(has "$last" "worst stall 76.12 ms (4.6 periods), 16 missed")" yes
gesture sprout-stops --signature-share 95
expect "the same record would pass at P3's 95 %" "$rc" 0

# Usage and unreadable input: never a pass.
run --presented "$work/none.txt" --surface x --session real
expect "an unreadable record: exit 2" "$rc" 2
printf '# presentprobe 1\n' >"$work/empty.txt"
run --presented "$work/empty.txt" --surface x --session real
expect "a record without frames: INCONCLUSIVE" "$rc:$(has "$last" "INCONCLUSIVE")" 2:yes

# The probe: it builds with -Werror against this machine's protocols, refuses the owner's socket, and measures a real compositor.
if command -v wayland-scanner >/dev/null && pkg-config --exists wayland-client wayland-protocols 2>/dev/null && command -v "${CC:-cc}" >/dev/null; then
  bin=$("$root/tests/tools/presentprobe/build.sh" "$work/tools" 2>"$work/build.err")
  expect "the probe builds (-Wall -Wextra -Werror)" "$([[ -x $bin ]] && echo yes || cat "$work/build.err")" yes
  if [[ -x $bin ]]; then
    expect "no WAYLAND_DISPLAY: exit 2" "$(env -u WAYLAND_DISPLAY "$bin" --seconds 1 >/dev/null 2>&1; echo $?)" 2
    expect "the owner's socket without --real: refused (exit 2) before any connection" \
      "$(XDG_RUNTIME_DIR=$work WAYLAND_DISPLAY=wayland-1 "$bin" --seconds 1 2>&1 >/dev/null; echo "rc $?")" \
      "presentprobe: refusing the owner's Wayland socket (wayland-1) without --real"$'\n'"rc 2"
    expect "a bad argument: exit 2" "$(WAYLAND_DISPLAY=none "$bin" --size 0 >/dev/null 2>&1; echo $?)" 2
    window=$("$root/tests/tools/presentprobe/build.sh" "$work/tools" gesturewindow 2>"$work/build.err")
    expect "the gate's window builds (-Wall -Wextra -Werror)" "$([[ -x $window ]] && echo yes || cat "$work/build.err")" yes
    expect "the gate's window refuses the owner's socket without --real" \
      "$(XDG_RUNTIME_DIR=$work WAYLAND_DISPLAY=wayland-1 "$window" 2>&1 >/dev/null; echo "rc $?")" \
      "gesturewindow: refusing the owner's Wayland socket (wayland-1) without --real"$'\n'"rc 2"
    expect "no compositor on the socket: exit 1" "$(XDG_RUNTIME_DIR=$work WAYLAND_DISPLAY=gf-none "$bin" --seconds 1 >/dev/null 2>&1; echo $?)" 1
    # Live, when a weston is installed: a private headless weston at 120 Hz in this test's own runtime directory.
    if command -v weston >/dev/null; then
      mkdir -m 700 "$work/rt"
      XDG_RUNTIME_DIR=$work/rt weston --no-config -B headless --renderer=pixman --shell=kiosk --refresh-rate=120000 -S gf-probe-test \
        --log="$work/weston.log" >/dev/null 2>&1 &
      wpid=$!
      for _ in $(seq 1 50); do [[ -S $work/rt/gf-probe-test ]] && break; sleep 0.1; done
      if [[ -S $work/rt/gf-probe-test ]]; then
        XDG_RUNTIME_DIR=$work/rt WAYLAND_DISPLAY=gf-probe-test "$bin" --seconds 1.5 >"$work/live.txt" 2>"$work/live.err"
        expect "live: the probe ends cleanly" "$?" 0
        expect "live: the presentation clock and the output are recorded" \
          "$(grep -c -E '^# (clock|offset_ns|output headless 120000 )' "$work/live.txt")" 3
        expect "live: more than 100 frames presented in 1.5 s at 120 Hz" "$(awk '$1 == "p" { n++ } END { print (n > 100) ? "yes" : n }' "$work/live.txt")" yes
        run --presented "$work/live.txt" --surface live --session nested --min-frames 50
        expect "live: judged against 120 Hz from the feedback" "$(has "$out" "refresh 120.00 Hz, period 8.333 ms from the presentation feedback")" yes
        expect "live: a nested-terms verdict, never a pass" "$([[ $rc == 1 || $rc == 2 ]] && echo yes || echo "$rc")" yes
        # The harness's --real path end to end on this private weston: the probe started and stopped around the requests, one
        # mark per request, the shell's IPC called (a stub qs: no shell here), the record judged on the real session's terms.
        mkdir -p "$work/stub"
        # The desktop the stand-in shows is in $work/desktop; with $work/stuck it does not change (a locked session).
        cat >"$work/stub/qs" <<STUB
#!/bin/sh
echo "\$*" >>"$work/ipc.log"
[ -e "$work/stuck" ] && exit 0
case "\$*" in *"desktops go next") echo 2 >"$work/desktop" ;; *"desktops go previous") echo 1 >"$work/desktop" ;; esac
STUB
        cat >"$work/stub/hyprctl" <<STUB
#!/bin/sh
case "\$*" in
  "activeworkspace -j") echo "{\"id\": \$(cat "$work/desktop")}" ;;
  "animations -j") echo "[[{\"name\": \"workspaces\", \"enabled\": true, \"style\": \"\$(cat "$work/style")\"}], []]" ;;
  "-j grassfield") echo "{\"features\": [\$(cat "$work/features")]}" ;;
  "monitors -j") echo '[{"focused": false, "transform": 0, "width": 100, "height": 100, "scale": 1, "x": 0, "y": 0}, {"focused": true, "transform": 1, "width": 1080, "height": 1920, "scale": 1.25, "x": 100, "y": 0}]' ;;
  *) echo "\$*" >>"$work/dispatch.log" ;;
esac
STUB
        echo 1 >"$work/desktop"; echo slide >"$work/style"; echo '"sprout"' >"$work/features"
        printf '#!/bin/sh\necho %s\n' "$$" >"$work/stub/systemctl"
        printf '#!/bin/sh\necho balanced\n' >"$work/stub/powerprofilesctl"
        chmod +x "$work/stub/qs" "$work/stub/systemctl" "$work/stub/powerprofilesctl" "$work/stub/hyprctl"
        # The power the harness reads (Q-164): on mains in Balanced, whatever this machine is.
        mkdir -p "$work/power/AC"
        echo Mains >"$work/power/AC/type" && echo 1 >"$work/power/AC/online"
        frames_real() { PATH=$work/stub:$PATH GRASSFIELD_POWER_SUPPLY=$work/power XDG_RUNTIME_DIR=$work/rt WAYLAND_DISPLAY=gf-probe-test "$root/scripts/gates/frame-pacing.sh" --real --out "$work/fp" "$@" 2>&1; }
        harness=$(frames_real overview 2)
        hrc=$?
        expect "harness --real: the power is printed" "$(has "$harness" "P3 (real): on mains, Balanced profile")" yes
        expect "harness --real: the Overview opened and closed twice through the shell's IPC" \
          "$(tr '\n' ';' <"$work/ipc.log")" "ipc --pid $$ call overview open;ipc --pid $$ call overview close;ipc --pid $$ call overview open;ipc --pid $$ call overview close;"
        rec=$(sed -n 's/^P3: records in \(.*\) (\*\.\(.*\)\.\*)$/\1\/overview.\2/p' <<<"$harness")
        win=$((250 + $(python3 -I -c 'import json, sys; print(json.load(open(sys.argv[1]))["motion"]["slow"]["value"])' "$root/ui/tokens/tokens.json") + 100))
        expect "harness --real: four marks, each the Overview's window (250 ms + motion.slow + 100 ms = $win ms)" \
          "$(awk '{ print $1, $3 }' "$rec.marks" 2>/dev/null | tr '\n' ';')" "open $win;close $win;open $win;close $win;"
        expect "harness --real: the probe's record ends cleanly (SIGINT)" "$(grep -c '^# end presented' "$rec.presented" 2>/dev/null)" 1
        expect "harness --real: a verdict on the real session's terms" "$(has "$harness" "P3 overview (n=2) [real, wp_presentation]: ")" yes
        expect "harness --real: its exit code is the verdict's" "$hrc" "$(python3 -I "$judge" --presented "$rec.presented" --marks "$rec.marks" --surface x --session real >/dev/null; echo $?)"
        # The gestures the compositor draws, played by the same path. record_of <harness's output> <surface>: the path of its files.
        record_of() { sed -n "s/^P3: records in \(.*\) (\*\.\(.*\)\.\*)\$/\1\/$2.\2/p" <<<"$1"; }
        : >"$work/ipc.log"
        harness=$(frames_real desktop-switch 1)
        rec=$(record_of "$harness" desktop-switch)
        expect "desktop-switch: to the next desktop and back, through the shell's own keys' path" "$(tr '\n' ';' <"$work/ipc.log")" \
          "ipc --pid $$ call desktops go next;ipc --pid $$ call desktops go previous;"
        expect "desktop-switch: a mark per switch, 250 ms + motion.slow + 100 ms = $win ms" "$(awk '{ print $1, $3 }' "$rec.marks" | tr '\n' ';')" "desktop-switch $win;desktop-switch $win;"
        expect "desktop-switch: the gate's window was there, and is gone" "$(awk '{ print $1 }' "$rec.window" | tr '\n' ' ')" "# ready open closed "
        touch "$work/stuck"
        harness=$(frames_real desktop-switch 1); hrc=$?
        rm "$work/stuck"
        expect "desktop-switch: a desktop that does not change has no verdict" "$hrc:$(has "$harness" "P3 desktop-switch: INCONCLUSIVE: the desktop did not change")" 2:yes
        echo fade >"$work/style"
        harness=$(frames_real desktop-switch 1); hrc=$?
        echo slide >"$work/style"
        expect "desktop-switch: Reduce Motion has no verdict" "$hrc:$(has "$harness" "INCONCLUSIVE: a desktop switch does not slide here (fade)")" 2:yes
        : >"$work/dispatch.log"
        harness=$(frames_real sprout 2)
        rec=$(record_of "$harness" sprout)
        sprout_win=$(($(python3 -I -c 'import json, sys; print(json.load(open(sys.argv[1]))["motion"]["sproutDuration"]["value"])' "$root/ui/tokens/tokens.json") + 100))
        # The focused display is turned: 1920 x 1080 device pixels at 1.25 from x = 100, so 1536 x 864 points; its bottom centre.
        call='dispatch hl.plugin.grassfield.sprout("gf-gesture-window", 844, 808, 48, 48)'
        expect "sprout: each opening is announced from a tile at the bottom centre of the focused display" "$(<"$work/dispatch.log")" "$call"$'\n'"$call"
        expect "sprout: a mark per opening, motion.sproutDuration + 100 ms = $sprout_win ms" "$(awk '{ print $1, $3 }' "$rec.marks" | tr '\n' ';')" "sprout $sprout_win;sprout $sprout_win;"
        expect "sprout: the window opened twice, each time inside its mark" \
          "$(awk -v ms="$sprout_win" 'FNR == NR { m[++i] = $2; next } $1 == "open" { d = ($2 - m[++o]) / 1e6; if (d >= 0 && d < ms) k++ } END { print o, k }' "$rec.marks" "$rec.window")" "2 2"
        echo '"minimize"' >"$work/features"
        harness=$(frames_real sprout 1); hrc=$?
        echo '"sprout"' >"$work/features"
        expect "sprout: without the plugin's feature, no verdict" "$hrc:$(has "$harness" "INCONCLUSIVE: the compositor plugin does not offer \"sprout\"")" 2:yes
        harness=$(frames_real --hand-seconds 1 resize); hrc=$?
        expect "resize: a window nobody resizes has no verdict" "$hrc:$(has "$harness" "INCONCLUSIVE: the window was being resized for 0 % of the time")" 2:yes
        harness=$("$root/scripts/gates/frame-pacing.sh" --proxy --out "$work/fp" sprout 1 2>&1); hrc=$?
        expect "--proxy does not judge what the compositor draws" "$hrc:$(has "$harness" "P3 sprout: INCONCLUSIVE")" 2:yes
        # The same on battery: judged like on mains in Low Power Mode (Q-166), the numbers without a verdict in Balanced.
        mkdir -p "$work/power/BAT0"
        echo Battery >"$work/power/BAT0/type" && echo Discharging >"$work/power/BAT0/status" && echo 0 >"$work/power/AC/online"
        printf '#!/bin/sh\necho power-saver\n' >"$work/stub/powerprofilesctl"
        harness=$(frames_real overview 1)
        hrc=$?
        expect "harness --real on battery in Low Power Mode: a verdict" "$(grep -c "NO VERDICT" <<<"$harness")" 0
        printf '#!/bin/sh\necho balanced\n' >"$work/stub/powerprofilesctl"
        harness=$(frames_real overview 1)
        hrc=$?
        expect "harness --real on battery in Balanced: measured, no verdict" "$hrc:$(has "$harness" "MEASURED, NO VERDICT (on battery, Balanced profile")" 2:yes
      else
        echo "  SKIP live probe run (the headless weston did not start: $(tail -n 3 "$work/weston.log" 2>/dev/null | tr '\n' ' '))"
      fi
      kill "$wpid" 2>/dev/null
      wait "$wpid" 2>/dev/null
      wpid=""
    else
      echo "  SKIP live probe run (no weston installed: pacman -S weston runs it against a private headless compositor)"
    fi
  fi
else
  echo "  SKIP the probe's build (wayland-scanner, wayland-protocols or a C compiler missing)"
fi

if ((fails == 0)); then echo "PASS frame_pacing_probe"; else echo "FAIL frame_pacing_probe: $fails"; exit 1; fi
