#!/usr/bin/env bash
# The ten-minute check of a published candidate (scripts/gates/ten-minutes.py) against stand-ins for the journal, the shell, systemd and
# the power: the times it reads, the versions it compares, the limits, and what it says when something is missing. No session.
set -uo pipefail
root=$(git -C "$(dirname "$0")" rev-parse --show-toplevel)
tool=$root/scripts/gates/ten-minutes.py
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
fails=0
expect() { # <name> <got> <want>
  if [[ $2 == "$3" ]]; then echo "  ok   $1"; else echo "  FAIL $1: got '$2', want '$3'"; fails=$((fails + 1)); fi
}
has() { [[ $1 == *"$2"* ]] && echo yes || echo "no: $1"; }

mkdir -p "$work/bin" "$work/root/usr/share/grassfield" "$work/root/sys/fs/cgroup/shell" "$work/root/proc" "$work/power/AC" "$work/power/BAT0"
echo 1.0.0-rc18 >"$work/root/usr/share/grassfield/VERSION"
echo Mains >"$work/power/AC/type"; echo 0 >"$work/power/AC/online"
echo Battery >"$work/power/BAT0/type"; echo Discharging >"$work/power/BAT0/status"
printf 'usage_usec 1\nnr_throttled 3\nthrottled_usec 2500000\n' >"$work/root/sys/fs/cgroup/shell/cpu.stat"
printf 'low 0\nhigh 593\nmax 0\noom 0\noom_kill 1\n' >"$work/root/sys/fs/cgroup/shell/memory.events"
printf 'processor\t: 0\nmodel name\t: Test Processor\n' >"$work/root/proc/cpuinfo"
mkdir "$work/root/proc/77"
echo '77 (busy (one)) S 1 1 1 0 -1 0 0 0 0 0 100 50 0 0 20 0 1 0 1 1 1' >"$work/root/proc/77/stat"

# The shell itself: it began 600 s ago on this kernel's clock, its ended programs used 37.5 s (user and system).
hz=$(getconf CLK_TCK)
mkdir "$work/root/proc/4242"
echo "4242 (quickshell) S 1 1 1 0 -1 0 0 0 0 0 9000 900 $((30 * hz)) $((15 * hz / 2)) 20 0 9 0 $((100 * hz)) 1 1" >"$work/root/proc/4242/stat"
echo "700.00 2000.00" >"$work/root/proc/uptime"

# The journal: rc17's session (a start of 9.5 s, everyday openings and the same check on battery and on mains), then rc18's boot (a start
# of 4.2 s, a restart of the shell). $work/journal grows with what the stand-ins below write.
cat >"$work/journal.py" <<'PY'
import json, sys
def line(at, boot, pid, message):
    print(json.dumps({"__REALTIME_TIMESTAMP": str(int(at * 1e6)), "_BOOT_ID": boot, "_PID": str(pid), "MESSAGE": message}))
q = "  INFO qml: grassfield-shell: "
unit = "Starting Grassfield shell (menu bar, Dock, notifications, polkit agent)..."
line(1000, "a", 1, unit)
line(1003, "a", 500, q + "started, version 1.0.0-rc17 plugin protocol gfc/1 lock x")
line(1009.5, "a", 500, q + "usable (menu bar and Dock drawn on 1 output(s))")
for i, ms in enumerate((400, 420, 440)):
    line(1100 + i, "a", 500, q + f"apps open->visible {ms} ms, 96 items")
line(1110, "a", 500, q + "search keystroke->results 31 ms, 8 results")
line(1200, "a", 9, "grassfield-ten-minutes: begin battery power-saver")
for i, ms in enumerate((900, 910, 920)):
    line(1201 + i, "a", 500, q + f"apps open->visible {ms} ms, 96 items")
    line(1211 + i, "a", 500, q + f"search open->visible {ms - 800} ms")
line(1300, "a", 9, "grassfield-ten-minutes: end")
line(1400, "a", 9, "grassfield-ten-minutes: begin mains balanced")
line(1401, "a", 500, q + "apps open->visible 7 ms, 96 items")
line(1402, "a", 9, "grassfield-ten-minutes: end")
line(2000, "b", 1, unit)
# A message with a control character comes as a list of bytes.
line(2002, "b", 600, list((q + "started, version 1.0.0-rc18 \x1b[0m").encode()))
line(2004.2, "b", 600, q + "usable (menu bar and Dock drawn on 1 output(s))")
line(3000, "b", 1, unit)
line(3000.5, "b", 4242, q + "started, version 1.0.0-rc18 plugin protocol gfc/1")
line(3001, "b", 4242, q + "usable (menu bar and Dock drawn on 1 output(s))")
line(3100, "b", 4242, q + "apps open->visible 150 ms, 96 items")
print("not json")
PY
cat >"$work/bin/journalctl" <<STUB
#!/bin/bash
echo "\$*" >"$work/journalctl.args"
[ -e "$work/no-journal" ] && exit 3
if [ -e "$work/late" ]; then rm "$work/late"; head -n -2 "$work/journal"; else cat "$work/journal"; fi
STUB
# The shell answers 60 ms after it was asked and says 40 ms; a closed session answers nothing. Search only knows toggle. The journal has
# its line 50 ms after the request, or $work/delay seconds later.
cat >"$work/bin/qs" <<STUB
#!/usr/bin/python3 -I
import json, os, sys, time
open("$work/qs.log", "a").write(" ".join(sys.argv[1:]) + "\n")
what = sys.argv[-2:]
state = "$work/search-open"
shown = what == ["apps", "open"]
if what == ["search", "toggle"]:
    shown = not os.path.exists(state)
    open(state, "w").close() if shown else os.remove(state)
if shown and not os.path.exists("$work/locked"):
    message = "  INFO qml: grassfield-shell: " + what[0] + " open->visible 40 ms" + (", 96 items" if what[0] == "apps" else "")
    open("$work/journal", "a").write(json.dumps({"__REALTIME_TIMESTAMP": str(int((time.time() + 0.05 + (float(open("$work/delay").read()) if os.path.exists("$work/delay") else 0)) * 1e6)), "_BOOT_ID": "b", "_PID": "4242", "MESSAGE": message}) + "\n")
    time.sleep(0.06)
STUB
cat >"$work/bin/systemd-cat" <<STUB
#!/usr/bin/python3 -I
import json, sys, time
open("$work/journal", "a").write(json.dumps({"__REALTIME_TIMESTAMP": str(int(time.time() * 1e6)), "_BOOT_ID": "b", "_PID": "9", "MESSAGE": " ".join(sys.argv[4:])}) + "\n")
STUB
printf '#!/bin/sh\ncat "%s/unit"\n' "$work" >"$work/bin/systemctl"
printf '#!/bin/sh\necho power-saver\n' >"$work/bin/powerprofilesctl"
chmod +x "$work/bin/"*
printf 'MainPID=4242\nControlGroup=/shell\nNRestarts=1\n' >"$work/unit"
check() { # <args...>: a fresh journal, then the tool
  python3 -I "$work/journal.py" >"$work/journal"
  rm -f "$work/qs.log" "$work/search-open"
  out=$(PATH=$work/bin:$PATH GRASSFIELD_TEN_ROOT=$work/root GRASSFIELD_TEN_PAUSE=0 GRASSFIELD_POWER_SUPPLY=$work/power python3 -I "$tool" "$@" 2>&1)
  rc=$?
}

check --openings 3
expect "within the owner's thresholds on battery (Q-166): PASS, exit 0" "$rc:$(tail -n 1 <<<"$out")" 0:PASS
expect "each threshold is said with its number" "$(sed -n '/^Verdict/,$p' <<<"$out" | tr -s ' ' | tr '\n' ';')" \
  "Verdict, on battery, Low Power Mode:; PASS the start: 4.2 s (at most 6 s); PASS Apps: 3 of 3 openings within 300 ms (needs 95 %); PASS Search: 3 of 3 openings within 300 ms (needs 95 %); PASS against 1.0.0-rc17: nothing is slower;PASS;"
expect "the version and the power" "$(has "$out" "Grassfield 1.0.0-rc18, on battery, Low Power Mode,")" yes
expect "Apps by open and close, Search by toggle, three times each" "$(sort "$work/qs.log" | uniq -c | awk '{ print $1, $6, $7 }' | tr '\n' ';')" "3 apps close;3 apps open;6 search toggle;"
expect "the start is the boot's first, from the launch to usable" "$(has "$out" "from the shell's launch to usable: 4.2 s")" yes
expect "Apps, by the shell's own time" "$(has "$out" "Apps, open->visible: median 40 ms, 95 % within 40 ms, slowest 40 ms (3)")" yes
expect "Search, from outside: what the shell took to answer is in it" "$(grep -cE '^Search, asked->answered: median ([6-9][0-9]|[1-9][0-9][0-9]) ms.*\(3\)$' <<<"$out")" 1
expect "the shell's limits since it started" \
  "$(has "$out" "since it started: processor quota 3 times (2.5 s), memory ceiling 593 times, killed for memory 1 times; restarted by systemd 1 times")" yes
expect "the shell's limits during the openings" "$(has "$out" "during the openings: processor quota 0 times (0.0 s), memory ceiling 0 times")" yes
expect "what the shell's ended programs cost since it started (GF-RQ-401)" \
  "$(has "$out" "Programs the shell started and that have ended: 37.5 s of processor in 10 minutes")" yes
expect "the same check on the earlier version, on the same power only (900 to 920 ms, not the 7 ms on mains)" \
  "$(grep -E '^  Apps open->visible' <<<"$out" | tr -s ' ')" " Apps open->visible 910 / 920 (3) 40 / 40 (3) faster"
expect "everyday use leaves the checks out, by version" "$(grep -E '^  1\.0\.0-rc1[78] ' <<<"$out" | tr -s ' ' | tr '\n' ';')" \
  " 1.0.0-rc17 9.5 s (1) 420 / 440 (3) - 31 / 31 (1); 1.0.0-rc18 4.2 s (1) 150 / 150 (1) - -;"
expect "the openings are marked in the journal for the next version" \
  "$(grep -c '"grassfield-ten-minutes: begin battery power-saver"\|"grassfield-ten-minutes: end"' <(python3 -I -c '
import json, sys
for l in open(sys.argv[1]):
    try: print(json.dumps(json.loads(l)["MESSAGE"]))
    except ValueError: pass' "$work/journal" | tail -n 8))" 2
expect "the journal is the user's own, the last 30 days" "$(grep -c -- '--user .*--since -30d' "$work/journalctl.args")" 1

# The owner's check of rc18 (29 December): on a computer whose disk was busy the lines reached the journal seconds late, and "3 of 10 did
# not show" was said of ten openings that all had.
echo 5 >"$work/delay"
touch "$work/late"
check --openings 3
rm "$work/delay"
expect "openings whose lines reach the journal late are counted" "$(has "$out" "Apps, open->visible: median 40 ms, 95 % within 40 ms, slowest 40 ms (3)")" yes
expect "and none is said missing" "$(grep -c "did not show" <<<"$out")" 0

# The same check: its start was rc16's, the computer had not been restarted since the update.
sed -i 's/line(2002, "b", 600, list((q + "started, version 1.0.0-rc18/line(2002, "b", 600, list((q + "started, version 1.0.0-rc17/' "$work/journal.py"
check --openings 1
sed -i 's/line(2002, "b", 600, list((q + "started, version 1.0.0-rc17/line(2002, "b", 600, list((q + "started, version 1.0.0-rc18/' "$work/journal.py"
expect "a start by the version before the update is not this one's" \
  "$(has "$out" "Start of 1.0.0-rc18: not measured, the computer has not been restarted since the update (this session began with 1.0.0-rc17, in 4.2 s).")" yes
expect "and leaves the check without a verdict, never a pass" "$rc:$(tail -n 1 <<<"$out")" "2:NO VERDICT: a part was not measured."

# A slower candidate is said so.
sed -i 's/open->visible 40 ms/open->visible 2000 ms/' "$work/bin/qs"
check --openings 1
expect "a slower version is marked" "$(grep -E '^  Search open->visible' <<<"$out" | tr -s ' ')" " Search open->visible 110 / 120 (3) 2000 / 2000 (1) slower"
expect "and fails, for the time it takes and for the version before" "$rc:$(grep -c '^  FAIL  *Search: 0 of 1 openings within 300 ms\|^  FAIL  *against 1.0.0-rc17: Apps and Search are slower' <<<"$out"):$(tail -n 1 <<<"$out" | cut -c1-5)" "1:2:FAIL:"

# The programs, by their share of one core between two samples of /proc; one that was already there counts what it used since.
expect "a program that did nothing is not listed" "$(has "$out" "in % of one core: none")" yes
of_tool() { # <python that uses t and hz>
  python3 -I -B -c '
import importlib.util, os, sys
spec = importlib.util.spec_from_file_location("t", sys.argv[1]); t = importlib.util.module_from_spec(spec); spec.loader.exec_module(t)
hz = os.sysconf("SC_CLK_TCK")
exec(sys.argv[2])' "$tool" "$1"
}
expect "two processes of a program are added up; a number given again to another program starts from nothing" \
  "$(of_tool 'print(t.busiest({("1", "10"): ("a", 5 * hz), ("2", "11"): ("old", 9 * hz)}, {("1", "10"): ("a", 6 * hz), ("2", "90"): ("b", hz), ("3", "91"): ("a", 2 * hz)}, 10))')" \
  "[(30.0, 'a', 2), (10.0, 'b', 1)]"
# A worker of the kernel takes the name of its work: 282 s since the computer started were read as ten seconds' (2826 % of one core).
expect "a process that took another name counts what it used since, under the name it has" \
  "$(of_tool 'print(t.busiest({("9", "5"): (t.program("kworker/u32:0-events"), 282 * hz)}, {("9", "5"): (t.program("kworker/u32:0-btrfs-endio"), 283 * hz)}, 10))')" \
  "[(10.0, 'kernel: btrfs-endio', 1)]"
expect "the kernel's workers by their work" \
  "$(of_tool 'print([t.program(n) for n in ("kworker/u32:21+flush-btrfs-2", "kworker/0:1", "kworker/3:0H-kblockd", "kitty")])')" \
  "['kernel: flush-btrfs-2', 'kernel worker', 'kernel: kblockd', 'kitty']"
expect "a process is known by its number and its start" \
  "$(GRASSFIELD_TEN_ROOT=$work/root of_tool 'print(t.processor_times()[("77", "1")])')" "('busy (one)', 150)"

# The thresholds at their edges (Q-166): 4 s on mains, 6 s on battery, 95 % within 300 ms on both, and no verdict on any other power.
judged() { # <condition> <start> <Apps, in ms> [asked] [slower]
  of_tool "code, lines = t.verdict($1, False, $2, {'Apps': $3}, ${4:-20}, 'before', ${5:-[]}); print(code, sum('FAIL  ' in l for l in lines))"
}
mains='("mains", "balanced")' battery='("battery", "power-saver")'
expect "4 s on mains passes, and a tenth more fails" "$(judged "$mains" 4.0 '[300] * 20'),$(judged "$mains" 4.1 '[300] * 20')" "0 0,1 1"
expect "6 s on battery passes, and a tenth more fails" "$(judged "$battery" 6.0 '[300] * 20'),$(judged "$battery" 6.1 '[300] * 20')" "0 0,1 1"
expect "one opening of twenty over 300 ms passes, two fail" "$(judged "$battery" 2.8 '[301] + [300] * 19'),$(judged "$battery" 2.8 '[301] * 2 + [300] * 18')" "0 0,1 1"
expect "an opening that did not show is not within 300 ms" "$(judged "$battery" 2.8 '[100] * 18')" "1 1"
expect "a surface slower than the version before fails" "$(judged "$battery" 2.8 '[100] * 20' 20 '["Apps"]')" "1 1"
expect "no opening measured, or a start not known: no verdict" "$(judged "$battery" 2.8 '[]'),$(judged "$battery" '"not in the journal"' '[100] * 20')" "2 0,2 0"
expect "a failure is said even when another part was not measured" "$(judged "$battery" '"not in the journal"' '[900] * 20')" "1 1"
expect "mains in Low Power Mode: no verdict, however slow" "$(judged '("mains", "power-saver")' 60 '[900] * 20')" "2 0"
expect "the power changed on the way: no verdict" "$(of_tool "print(t.verdict($mains, True, 1.0, {'Apps': [1]}, 1, None, [])[0])")" 2

# What is missing is said, never made up.
touch "$work/locked"
check --openings 2
expect "a session that shows nothing: said for each surface" "$(has "$out" "Apps, open->visible: not measured; 2 of 2 did not show")" yes
expect "and no verdict" "$rc:$(tail -n 1 <<<"$out")" "2:NO VERDICT: a part was not measured."
rm "$work/locked"
rm "$work/root/proc/uptime"
check --no-play
expect "a cost that cannot be read is said so" "$(has "$out" "that have ended: not readable")" yes
expect "--no-play asks the shell nothing, and has no verdict" "$([[ -e $work/qs.log ]] && echo asked || echo no):$rc" no:2
touch "$work/no-journal"
check --no-play
expect "an unreadable journal is said" "$(has "$out" "The user's journal could not be read")" yes
rm "$work/no-journal"
echo MainPID=0 >"$work/unit"
check
expect "no shell: no verdict, and why" "$rc:$(has "$out" "no running grassfield-shell.service")" 2:yes
check --openings 0
expect "a bad argument: exit 2" "$rc" 2

if ((fails == 0)); then echo "PASS ten_minutes"; else echo "FAIL ten_minutes: $fails"; exit 1; fi
