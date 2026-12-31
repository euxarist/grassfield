#!/usr/bin/env bash
# Offline test of the gate tooling (scripts/gates/, GF-008): the measurements are checked on processes and files whose
# answer is known. No compositor, no session. Needs gcc/gcov, python3, awk.
set -uo pipefail
root=$(git -C "$(dirname "$0")" rev-parse --show-toplevel)
# shellcheck source=../../scripts/gates/lib.sh
. "$root/scripts/gates/lib.sh"
work=$(mktemp -d)
bg=()
cleanup() { for p in "${bg[@]}"; do kill "$p" 2>/dev/null; done; rm -rf "$work"; }
trap cleanup EXIT
fails=0
expect() { # <name> <got> <want>
  if [[ $2 == "$3" ]]; then echo "  ok   $1"; else echo "  FAIL $1: got '$2', want '$3'"; fails=$((fails + 1)); fi
}
rc_of() { "$@" >/dev/null 2>&1; echo $?; }

# The power the gates read (Q-164): a computer on mains in Balanced, whatever this machine is; the cases below change it.
power=$work/power tools=$work/tools
mkdir -p "$power/AC" "$tools"
echo Mains >"$power/AC/type" && echo 1 >"$power/AC/online"
printf '#!/bin/sh\ncat "%s/profile"\n' "$work" >"$tools/powerprofilesctl"
chmod 755 "$tools/powerprofilesctl"
echo balanced >"$work/profile"
export GRASSFIELD_POWER_SUPPLY=$power PATH=$tools:$PATH

python3 -I "$root/scripts/gates/frame_pacing.py" --selftest || fails=$((fails + 1))
python3 -I "$root/scripts/gates/session_start.py" --selftest || fails=$((fails + 1))
"$root/scripts/dev/check-version.sh" --selftest || fails=$((fails + 1))
"$root/scripts/dev/check-licenses.sh" --selftest || fails=$((fails + 1))
"$root/scripts/gates/version-agreement.sh" --selftest || fails=$((fails + 1))
"$root/scripts/gates/rc-toolkit.sh" --selftest || fails=$((fails + 1))
"$root/scripts/gates/vm-bench.sh" --selftest || fails=$((fails + 1))

# The user's compositor rebuild (/usr/src/grassfield-compositor as the package lays it out: no ../cmake, the pacman source id in
# VERSION, the product version in cmake/VERSION) must configure and carry the product version.
if command -v cmake >/dev/null && command -v ninja >/dev/null && pkg-config --exists hyprland; then
  rb=$work/usr-src/grassfield-compositor
  mkdir -p "$rb"
  # The very list the PKGBUILD installs (packaging/arch/compositor-rebuild-sources.txt).
  while read -r from to; do
    [[ -z $from || $from == \#* ]] && continue
    mkdir -p "$(dirname "$rb/$to")"
    cp -r "$root/$from" "$rb/$to"
  done <"$root/packaging/arch/compositor-rebuild-sources.txt"
  echo "1.0.0rc1-1" >"$rb/VERSION"
  # Every folder and file the build names is shipped, also those only another Hyprland asks for (compat/, after 0.57). Apart: the
  # unit tests, what the repository has beside compositor/ (cmake/ is shipped in its place) and the build's own output.
  absent=
  while read -r path; do
    [[ $path == tests/* || $path == ../* || $path == build || -e $rb/$path ]] || absent+=" $path"
  done < <(grep -oE '\$\{CMAKE_CURRENT_SOURCE_DIR\}/[A-Za-z0-9_./-]+' "$rb/CMakeLists.txt" | sed 's|^[^/]*/||' | sort -u)
  expect "the shipped rebuild sources hold every path the build names" "${absent:-none}" none
  expect "the shipped rebuild sources configure" "$(rc_of cmake -S "$rb" -B "$work/usr-src/build" -G Ninja -DGRASSFIELD_BUILD_TESTS=OFF)" 0
  expect "and compile the product version in" "$(grep -c "GRASSFIELD_VERSION=.*$(tr -d '[:space:]' <"$root/VERSION")" "$work/usr-src/build/build.ninja" | awk '$1 > 0 {print "yes"}')" yes
else
  echo "  SKIP the shipped rebuild layout (cmake, ninja or the hyprland headers missing)"
fi

# The environmental-line filter of global_menus.sh on lines in the real shell.log format (timestamp, two spaces, level).
. "$root/tests/integration/env_lines.sh"
real_pam='2026-10-23 03:35:20.400  WARN qml: grassfield-lock: dev: PAM is suppressed on the lock (no real authentication; set GRASSFIELD_DEV_ALLOW_PAM=1 for the L2 failure-path test)'
qs_polkit='2026-10-23 03:35:21.100 ERROR quickshell.service.polkit: failed to register listener: Operation not permitted'
elsewhere='2026-10-23 03:35:22.000  WARN qml: boom ERROR quickshell.service.polkit: failed to register listener: in the middle'
other_lock='2026-10-23 03:35:23.000  WARN qml: grassfield-lock: dev: PAM is suppressed on the lock (and another thing)'
real_issue='2026-10-23 03:35:24.000  WARN qml: TypeError: Cannot read property x of null'
left=$(printf '%s\n' "$real_pam" "$qs_polkit" "$elsewhere" "$other_lock" "$real_issue" | filter_env_lines)
expect "the real PAM line is environmental" "$([[ $left != *"PAM is suppressed on the lock (no real"* ]] && echo yes)" yes
expect "Quickshell's polkit line, with its timestamp, is environmental" "$([[ $left != *"Operation not permitted"* ]] && echo yes)" yes
expect "the same text in the middle of another line stays visible" "$([[ $left == *"in the middle"* ]] && echo yes)" yes
expect "a longer lock message stays visible" "$([[ $left == *"and another thing"* ]] && echo yes)" yes
expect "a real issue stays visible" "$([[ $left == *"TypeError"* ]] && echo yes)" yes
expect "exactly three lines are left" "$(wc -l <<<"$left")" 3

# PKGBUILD prepare(): a rerun for another commit starts from nothing (stale build directories answered "no work to do").
pk=$work/pkg
mkdir -p "$pk/src/compositor-build" "$pk/src/compositor-out" "$pk/src/files-build" "$pk/src/snapshot"
echo stale >"$pk/src/compositor-build/stale" && echo stale >"$pk/src/compositor-out/libgfcore.a" && echo stale >"$pk/src/files-build/x" && echo old >"$pk/src/snapshot/old"
started=$(date +%s)
sleep 1
(
  startdir=$root/packaging/arch srcdir=$pk/src
  # shellcheck source=/dev/null
  . "$root/packaging/arch/PKGBUILD"
  prepare >/dev/null 2>&1
)
expect "prepare removes the build and output directories of an earlier run" "$([[ ! -e $pk/src/compositor-build && ! -e $pk/src/compositor-out && ! -e $pk/src/files-build && ! -e $pk/src/snapshot/old ]] && echo yes)" yes
expect "prepare extracts HEAD with the time of now (a newer VERSION file than the run start)" "$([[ $(stat -c %Y "$pk/src/snapshot/VERSION" 2>/dev/null || echo 0) -ge $started ]] && echo yes)" yes
expect "prepare records the commit" "$(<"$pk/src/BUILD-COMMIT")" "$(git -C "$root" rev-parse HEAD)"

# Release engineering checks on this tree, and the backup recipe on a throwaway folder.
expect "one version source" "$(rc_of "$root/scripts/dev/check-version.sh")" 0
expect "licence notices" "$(rc_of "$root/scripts/dev/check-licenses.sh")" 0
mkdir "$work/bk"
expect "backup writes a verified bundle" "$(rc_of "$root/scripts/dev/backup.sh" "$work/bk")" 0
expect "backup left one bundle and its checksum" "$(find "$work/bk" -type f | wc -l)" 2
expect "backup refuses a folder inside the repository" "$(rc_of "$root/scripts/dev/backup.sh" "$root/docs")" 2

# lib: CPU percent and ticks.
expect "cpu pct" "$(gate_cpu_pct 100 10 100)" "10.000"
expect "ticks readable" "$([[ $(gate_ticks $$) =~ ^[0-9]+$ ]] && echo yes)" yes
expect "rss readable" "$([[ $(gate_rss_kb $$) =~ ^[0-9]+$ ]] && echo yes)" yes

# P1 on a busy and an idle process.
yes >/dev/null &
busy=$!
bg+=("$busy")
sleep 100 &
idle=$!
bg+=("$idle")
out=$("$root/scripts/gates/idle-cpu.sh" --pid "$idle=idle-sleep" --seconds 4 --interval 1 --min-seconds 2 --gate-seconds 1 --real-session 2>&1)
rc=$?
expect "P1 idle process passes" "$rc" 0
expect "P1 of a process that starts nothing: its programs cost nothing, and it says since when" \
  "$(grep -c "^P1:   programs it started and that ended: 0.000 % of one core in the window, 0.0 s of processor in the [0-9]* minutes since it began (not in the sum)$" <<<"$out")" 1
expect "P1 prints the verdict with samples" "$([[ $out == *"P1: PASS"*"4 samples"* ]] && echo yes)" yes
# A process that sleeps while the programs it starts work: P1's sum does not see them (GF-RQ-401), the line under it does.
bash -c 'while :; do timeout 0.4 yes >/dev/null; sleep 0.1; done' &
parent=$!
bg+=("$parent")
sleep 1
out=$("$root/scripts/gates/idle-cpu.sh" --pid "$parent=starts-programs" --seconds 4 --interval 1 --min-seconds 2 --gate-seconds 1 --real-session 2>&1)
expect "P1 says what the programs a process started cost, beside its own time" \
  "$(sed -n 's/^P1:   programs it started and that ended: \([0-9]*\)\..* % of one core in the window, \([0-9]*\)\.[0-9] s of processor.*/\1 \2/p' <<<"$out" | awk '{ print ($1 >= 20 && $2 >= 1) ? "yes" : "no: " $0 }')" yes
kill "$parent"
out=$("$root/scripts/gates/idle-cpu.sh" --pid "$busy=busy-yes" --seconds 4 --interval 1 --min-seconds 2 --gate-seconds 1 --real-session 2>&1)
rc=$?
expect "P1 busy process fails" "$rc" 1
expect "P1 reports the CPU" "$([[ $out == *"P1: FAIL"* ]] && echo yes)" yes
expect "P1 short window is inconclusive" "$(rc_of "$root/scripts/gates/idle-cpu.sh" --pid "$idle" --seconds 3 --interval 1 --min-seconds 100)" 2
expect "P1 without a target is an error" "$(rc_of "$root/scripts/gates/idle-cpu.sh" --seconds 3)" 2
expect "P1 short window is a proxy, never a pass" "$(rc_of "$root/scripts/gates/idle-cpu.sh" --pid "$idle" --seconds 3 --interval 1 --min-seconds 2)" 2
# --real finds the session by its units (A11-39: it looked for a command line the service has not had since GF-115; GF-RQ-201: it
# looked for the menu bridge by a name the kernel cuts at 15 characters, and never found it). A stand-in systemctl answers for the
# three units, each with a process of its own.
sleep 100 &
idle2=$!
sleep 100 &
idle3=$!
bg+=("$idle2" "$idle3")
units() { # <pid of the shell> <of the security process> <of the menu bridge>; 0: the unit has no main process
  printf '#!/bin/sh\ncase "$*" in *grassfield-shell.service*) echo %s ;; *grassfield-security.service*) echo %s ;; *grassfield-menu-bridge.service*) echo %s ;; esac\n' "$@" >"$tools/systemctl"
  chmod 755 "$tools/systemctl"
}
real_idle() { "$root/scripts/gates/idle-cpu.sh" --real --seconds 3 --interval 1 --min-seconds 2 --gate-seconds 1 2>&1; }
units "$idle" "$idle2" "$idle3"
out=$(real_idle)
rc=$?
expect "P1 --real passes on an idle session, on mains in Balanced" "$rc" 0
expect "P1 on mains allows half a point" "$([[ $out == *"<= 0.500 % (baseline 0 + 0.5)"* ]] && echo yes)" yes
expect "P1 --real measures the three processes, each by its unit" \
  "$(sed -n 's/^P1: \(grassfield-[a-z-]*\) (real session) (pid \([0-9]*\)).*/\1 \2/p' <<<"$out" | tr '\n' ';')" "grassfield-shell $idle;grassfield-security $idle2;grassfield-menu-bridge $idle3;"
expect "P1 --real sums the three" "$([[ $out == *"3 process(es)"* ]] && echo yes)" yes
expect "P1 --real says the power" "$([[ $out == *"P1: on mains, Balanced profile"* ]] && echo yes)" yes
units "$idle" "$idle2" 0
out=$(real_idle)
rc=$?
expect "P1 --real without the menu bridge is inconclusive, and names it" "$rc $([[ $out == *"needed and not found: grassfield-menu-bridge"* ]] && echo yes)" "2 yes"
expect "P2 --real does without the menu bridge (it is listed, never summed)" "$(rc_of "$root/scripts/gates/rss.sh" --real --baseline-mb 100)" 0
units "$idle" 0 "$idle3"
expect "P1 --real without the security process is inconclusive" "$(real_idle >/dev/null; echo $?)" 2
units "$idle" "$idle2" "$idle3"
# The same session on battery in Low Power Mode: a verdict too, with one point (owner decision Q-166).
mkdir -p "$power/BAT0" "$power/mouse"
echo Battery >"$power/BAT0/type" && echo Discharging >"$power/BAT0/status" && echo 0 >"$power/AC/online"
echo Battery >"$power/mouse/type" && echo Device >"$power/mouse/scope" && echo Discharging >"$power/mouse/status"
echo power-saver >"$work/profile"
out=$(real_idle)
rc=$?
expect "P1 on battery in Low Power Mode: judged, with one point" "$rc $([[ $out == *"P1: PASS: sum "*"<= 1.000 % (baseline 0 + 1.0)"* ]] && echo yes)" "0 yes"
echo balanced >"$work/profile"
out=$(real_idle)
rc=$?
expect "P1 on battery in Balanced: neither measurement, the numbers and no verdict" "$rc $([[ $out == *"NO VERDICT (on battery, Balanced profile: the gate is measured on mains"*"within 0.500 %"* ]] && echo yes)" "2 yes"
power_is() { # <AC online> <battery status, or none> <profile>
  echo "$1" >"$power/AC/online"
  if [[ $2 == none ]]; then echo 0 >"$power/BAT0/present"; else rm -f "$power/BAT0/present"; echo "$2" >"$power/BAT0/status"; fi
  echo "$3" >"$work/profile"
  p=$(gate_power)
  echo "$p: $(gate_condition "$p")"
}
expect "power: battery, Balanced: neither measurement" "$(power_is 0 Discharging balanced)" "battery balanced: none"
expect "power: mains, Low Power Mode: neither" "$(power_is 1 Charging power-saver)" "mains power-saver: none"
expect "power: a charger too weak for the computer: neither" "$(power_is 1 Discharging balanced)" "unknown balanced: none"
expect "power: no battery but a mouse's: on mains" "$(power_is 0 none balanced)" "mains balanced: mains"
expect "power: a full battery on mains" "$(power_is 1 Full balanced)" "mains balanced: mains"
expect "power: unplugged during the measurement: no verdict" "$([[ $(gate_no_verdict "mains balanced" "battery balanced") == "the power changed"* ]] && echo yes)" yes
expect "power: on mains in Balanced, and on battery in Low Power Mode, nothing stands in the way" "$(gate_no_verdict "mains balanced" "mains balanced")$(gate_no_verdict "battery power-saver" "battery power-saver")" ""
expect "power: on battery in Balanced: no verdict" "$([[ $(gate_no_verdict "battery balanced" "battery balanced") == *"the gate is measured on mains in Balanced"* ]] && echo yes)" yes
expect "power: without powerprofilesctl the profile is unknown: no verdict" "$(rm "$tools/powerprofilesctl"; PATH=$tools:/usr/bin:/bin; hash -r; command -v powerprofilesctl >/dev/null || gate_condition "$(gate_power)")" none
printf '#!/bin/sh\ncat "%s/profile"\n' "$work" >"$tools/powerprofilesctl"
chmod 755 "$tools/powerprofilesctl"
rm -rf "$power/BAT0" "$power/mouse"
printf '#!/bin/sh\nexit 1\n' >"$tools/systemctl"
expect "P1 --real without the session is inconclusive" "$(rc_of "$root/scripts/gates/idle-cpu.sh" --real --seconds 3)" 2
rm "$tools/systemctl"
# The busy process is allowed when the baseline is as busy.
expect "P1 baseline" "$(rc_of "$root/scripts/gates/idle-cpu.sh" --pid "$busy" --baseline-pid "$busy" --seconds 3 --interval 1 --min-seconds 2 --gate-seconds 1 --real-session)" 0
expect "P1 --pid without --real-session is a proxy, never a pass" "$(rc_of "$root/scripts/gates/idle-cpu.sh" --pid "$idle" --seconds 3 --interval 1 --min-seconds 2 --gate-seconds 1)" 2

# P2: a process against a baseline.
mb=$(($(gate_rss_kb "$idle") / 1000))
expect "P2 below baseline + delta passes" "$(rc_of "$root/scripts/gates/rss.sh" --pid "$idle" --baseline-mb "$mb")" 0
expect "P2 above baseline + delta fails" "$(rc_of "$root/scripts/gates/rss.sh" --pid "$idle" --baseline-mb 0 --max-delta-mb 0)" 1
expect "P2 without a baseline is inconclusive" "$(rc_of "$root/scripts/gates/rss.sh" --pid "$idle")" 2

# Q3: gcov summary of a program with one uncovered line.
mkdir "$work/cov"
printf 'int f(int x){\n if (x>1)\n  return 1;\n return 0;\n}\nint main(){return f(0);}\n' >"$work/cov/a.c"
if (cd "$work/cov" && gcc --coverage -O0 a.c -o a && ./a); then
  line=$(python3 -I "$root/scripts/gates/coverage_report.py" --label toy --obj-dir "$work/cov" --source-dir "$work/cov")
  expect "coverage of the toy program" "$line" "coverage toy: 80.0 % of 5 lines (4 covered) in 1 files"
  expect "coverage below the minimum fails" "$(rc_of python3 -I "$root/scripts/gates/coverage_report.py" --label toy --obj-dir "$work/cov" --source-dir "$work/cov" --min 90)" 1
  expect "coverage at the minimum passes" "$(rc_of python3 -I "$root/scripts/gates/coverage_report.py" --label toy --obj-dir "$work/cov" --source-dir "$work/cov" --min 80)" 0
  expect "no data is an error" "$(rc_of python3 -I "$root/scripts/gates/coverage_report.py" --label none --obj-dir "$work" --source-dir "$work/none")" 2
else
  echo "  SKIP coverage (gcc --coverage unavailable)"
fi

# P5 from a saved journal: counted from the launch of the shell (ADR-0006, OD-1), whose line systemd writes with the unit's own
# Description=, so a new description fails here and not at the owner's.
shell_unit=$(sed -n 's/^Description=//p' "$root/packaging/systemd/grassfield-shell.service")
p5_login() { # <day> [usable at second]: a login at 00:30:50, the shell launched 5 s later
  printf '%s\n' "$1T00:30:50.000000+02:00 h uwsm_hyprland.desktop[898]: Starting hyprland.desktop and waiting while it is running..." \
    "$1T00:30:55.000000+02:00 h systemd[888]: Starting $shell_unit..." "$1T00:30:55.020000+02:00 h systemd[888]: Started $shell_unit."
  [[ -z ${2:-} ]] || echo "$1T00:30:$2.250000+02:00 h qs[2000]:  INFO qml: grassfield-shell: usable (menu bar and Dock drawn on 1 output(s))"
}
p5_login 2026-10-23 58 >"$work/j.txt"
out=$("$root/scripts/gates/session-start.sh" --file "$work/j.txt" 2>&1)
rc=$?
expect "P5 counts from the shell's launch, and prints the total from the login" "$([[ $out == *"launch to usable 3.25 s; from the login 8.25 s"* ]] && echo yes)" yes
expect "P5 has no verdict on a login whose power nobody says" "$rc $([[ $out == *"MEASURED, NO VERDICT"*"--power"* ]] && echo yes)" "2 yes"
expect "P5 on mains: 4 s at most (Q-166)" "$("$root/scripts/gates/session-start.sh" --power mains --file "$work/j.txt" | grep -c 'PASS.*needs a median <= 4 s on mains')" 1
p5_login 2026-10-23 59 >"$work/slow.txt"
expect "P5 4.25 s fails on mains and passes on battery (6 s)" \
  "$(rc_of "$root/scripts/gates/session-start.sh" --power mains --file "$work/slow.txt") $(rc_of "$root/scripts/gates/session-start.sh" --power battery --file "$work/slow.txt")" "1 0"
expect "P5 a power that is neither is refused" "$(rc_of "$root/scripts/gates/session-start.sh" --power full --file "$work/slow.txt")" 2
expect "P5 a bound of one's own is compared, never a verdict" "$("$root/scripts/gates/session-start.sh" --file "$work/j.txt" --max-s 1.0 | grep -c 'NO VERDICT.*over the 1 s'; rc_of "$root/scripts/gates/session-start.sh" --file "$work/j.txt" --max-s 60)" $'1\n2'
# Several boots: the last login is the newest one, whatever the order the journals are read in.
stub=$(mktemp -d)
p5_login 2026-10-22 57 >"$stub/-1" && p5_login 2026-10-23 >"$stub/0"
printf '#!/bin/sh\nwhile [ "$1" != -b ]; do shift; done\ncat "%s/$2"\n' "$stub" >"$stub/journalctl"
chmod 755 "$stub/journalctl"
out=$(PATH="$stub:$PATH" "$root/scripts/gates/session-start.sh" --boots 2 2>&1)
rc=$?
expect "P5 the newest login never usable fails, with an older one that was" "$rc $([[ $out == *"FAIL: the last login never reached"* ]] && echo yes)" "1 yes"
# This boot's login alone is taken to be on the power of now; older ones are not.
p5_login 2026-10-23 59 >"$stub/0"
live() { PATH="$stub:$PATH" "$root/scripts/gates/session-start.sh" "$@" 2>&1; }
echo 1 >"$power/AC/online"; echo balanced >"$work/profile"
expect "P5 this boot's login is judged on the power of now, and says so" "$(live | grep -c "taken to be on the same power\|FAIL.*<= 4 s on mains")" 2
expect "P5 several boots have no verdict without --power" "$(live --boots 2 | grep -c "NO VERDICT")" 1
echo power-saver >"$work/profile"
expect "P5 on mains in Low Power Mode has no verdict" "$(live | grep -c "NO VERDICT")" 1
echo balanced >"$work/profile"
rm -rf "$stub"

if ((fails == 0)); then echo "PASS gates"; else echo "FAIL gates: $fails"; exit 1; fi
