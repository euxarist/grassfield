#!/usr/bin/env bash
# What a heavy site or app does to the computer (scripts/gates/heavy-load.py), against stand-ins for the journal, the core dumps and /proc:
# what it finds, what it leaves out, and that it prints no command line. No session.
set -uo pipefail
root=$(git -C "$(dirname "$0")" rev-parse --show-toplevel)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
fails=0
expect() { # <name> <got> <want>
  if [[ $2 == "$3" ]]; then echo "  ok   $1"; else echo "  FAIL $1: got '$2', want '$3'"; fails=$((fails + 1)); fi
}
has() { grep -cF -- "$1" <<<"$out"; }

mkdir -p "$work/bin" "$work/root/proc/50" "$work/root/proc/51" "$work/root/proc/pressure" "$work/root/sys/devices/system/cpu/cpu0/cpufreq"
echo 4500000 >"$work/root/sys/devices/system/cpu/cpu0/cpufreq/cpuinfo_max_freq"
echo 800000 >"$work/root/sys/devices/system/cpu/cpu0/cpufreq/scaling_cur_freq"
for p in cpu memory io; do echo "some avg10=42.50 avg60=0 avg300=0 total=1" >"$work/root/proc/pressure/$p"; done
printf 'MemTotal: 16777216 kB\nMemAvailable: 2097152 kB\nSwapTotal: 0 kB\nSwapFree: 0 kB\n' >"$work/root/proc/meminfo"
echo '50 (chromium) S 1 1 1 0 -1 0 0 0 0 0 100 50 0 0 20 0 1 0 1 1 1' >"$work/root/proc/50/stat"
printf '/usr/lib/chromium/chromium\0--type=renderer\0--secret=https://meet.example/abc\0' >"$work/root/proc/50/cmdline"
printf 'Rss: 900 kB\nPss: 2048000 kB\n' >"$work/root/proc/50/smaps_rollup"
echo '51 (chromium) S 1 1 1 0 -1 0 0 0 0 0 1 1 0 0 20 0 1 0 1 1 1' >"$work/root/proc/51/stat"
printf '/usr/lib/chromium/chromium --type=utility --utility-sub-type=video_capture.mojom.VideoCaptureService --x=y' >"$work/root/proc/51/cmdline"
printf 'Pss: 1024 kB\n' >"$work/root/proc/51/smaps_rollup"

# The journal: the start before this one froze. Its kernel lines come with two that only look like faults.
cat >"$work/bin/journalctl" <<'STUB'
#!/usr/bin/python3 -I
import json, re, sys, time
a, now = sys.argv[1:], time.time()
def lines(rows):
    want = a[a.index("-g") + 1] if "-g" in a else ""
    for hours, unit, m in rows:
        if re.search(want, m):
            print(json.dumps({"__REALTIME_TIMESTAMP": str(int((now - hours * 3600) * 1e6)), "USER_UNIT": unit, "MESSAGE": m}) if "json" in a else m)
if "--list-boots" in a:
    print(json.dumps([{"index": i, "boot_id": b, "first_entry": int((now - f * 3600) * 1e6), "last_entry": int((now - l * 3600) * 1e6)}
                      for i, b, f, l in ((-3, "old", 900, 890), (-2, "clean", 50, 40), (-1, "frozen", 30, 20), (0, "now", 2, 0))]))
elif "-b" in a:
    print("Reached target System Power Off." if "clean" in a else "Started something.")
elif "_TRANSPORT=kernel" in a:
    lines([(21, "", "i915 0000:00:02.0: [drm] GPU HANG: ecode 9:1:85dffffb, in Hyprland [1234]"), (20.5, "", "i915 0000:00:02.0: [drm] GPU HANG: ecode 9:1:85dffffb, in Hyprland [99]"),
           (20, "", "Out of memory: Killed process 4321 (chromium) total-vm:1kB"),
           (19, "", "nvme nvme0: Shutdown timeout set to 10 seconds"), (19, "", "BTRFS info (device dm-0): bdev /dev/dm-0 errs: wr 0, rd 0, flush 0, corrupt 0, gen 0")])
elif "--user" in a:
    lines([(20, "app-chromium-77.scope", "app-chromium-77.scope: Failed with result 'oom-kill'."), (19, "app-chromium-78.scope", "systemd-oomd killed 34 process(es) in this unit."), (20, "grassfield-shell.service", "grassfield-shell.service: Scheduled restart job, restart counter is at 3."),
           (20, "my-own-thing.service", "my-own-thing.service: Failed with result 'exit-code'.")])
STUB
printf '#!/bin/sh\necho %s\n' "'[{\"time\":1798000000000000,\"sig\":11,\"exe\":\"/usr/lib/chromium/chromium\"},{\"time\":1798100000000000,\"sig\":11,\"exe\":\"/usr/lib/chromium/chromium\"}]'" >"$work/bin/coredumpctl"
chmod +x "$work/bin/"*
run() { out=$(PATH=$work/bin:$PATH GRASSFIELD_HEAVY_ROOT=$work/root XDG_RUNTIME_DIR=$work python3 -I "$root/scripts/gates/heavy-load.py" --seconds 1 "$@" 2>&1); rc=$?; }

run
expect "printed: exit 0" "$rc" 0
expect "the start that froze is told from the one that was shut down, and an old one is left out" \
  "$(has "ENDED WITHOUT SHUTTING DOWN"):$(has ": shut down"):$(has "running now")" 1:1:1
expect "crashes by program and signal" "$(has "chromium: SIGSEGV, 2 times")" 1
expect "the graphics card, one line for two that differ by a number" "$(has "the graphics card hung or was reset: 2 times"):$(has "GPU HANG")" 1:1
expect "memory that ran out" "$(has "memory ran out: 1 times")" 1
expect "a disk that starts is not a disk error" "$(has "a disk error")" 0
expect "the session's services that failed" "$(has "app-chromium.scope: oom-kill, 1 times"):$(has "grassfield-shell.service: started again, 1 times")" 1:1
expect "an app closed for want of memory, by systemd-oomd" "$(has "app-chromium.scope: closed because the apps waited too long for memory, 1 times")" 1
expect "a service of the person's own is not named" "$(has "my-own-thing")" 0
expect "the processor's speed beside what it can do" "$(has "the fastest core at 800 to 800 MHz, on average 800, of 4500")" 1
expect "the memory, and the time programs wait" "$(has "2.0 to 2.0 GB free, on average 2.0, of 16"):$(has "for the processor 42 to 42 %")" 1:1
expect "a browser's processes by their kind" "$(has "chromium (renderer) 2000, chromium (utility video_capture) 1")" 1
expect "never the command line" "$(has "meet.example")" 0
expect "a compositor that is not there is said so" "$(has "the compositor was not found")" 1
run --seconds 0
expect "a bad argument: exit 2" "$rc" 2

if ((fails == 0)); then echo "PASS heavy_load"; else echo "FAIL heavy_load: $fails"; exit 1; fi
