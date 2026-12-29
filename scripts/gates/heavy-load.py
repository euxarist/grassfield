#!/usr/bin/env python3
"""What a heavy site or a heavy app does to the computer: what crashed in the last days, then thirty seconds of the load now.

  python3 -I heavy-load.py [--days N] [--seconds N]

One file, the standard library, no source tree: a person who saw the computer freeze or an app close runs it on the installed session, during
the heavy work itself (a video call, for example). It only reads. It prints:
  - the computer's starts: which ended without shutting down (a freeze, then the power button), as far as the journal says;
  - the desktop's sessions: when each started, and whether it ended because it was asked to;
  - the programs that crashed (systemd's core dumps: the program's name, the signal, how often, the last time; never a core file);
  - what the kernel said: memory that ran out, a graphics card that hung, a processor too hot, a program stuck, a disk or hardware error;
  - the session's own services that failed or were started again (Grassfield, the compositor, sound, portals, browsers);
  - for thirty seconds, now: the processor's speed and heat, the memory, the disk, how long programs wait for each (/proc/pressure), the programs
    that use the most, a browser's by their kind, and how long the compositor takes to answer.
It changes nothing, sends nothing and writes no file. It prints no window title, address, file name or command line.
Exit: 0 printed, 2 usage. Test hooks: GRASSFIELD_HEAVY_ROOT prefixes /proc and /sys (tests/shell/heavy_load.sh).
"""
import argparse
import collections
import glob
import json
import os
import re
import signal
import socket
import subprocess
import sys
import time

ROOT = os.environ.get("GRASSFIELD_HEAVY_ROOT", "")
KERNEL = (
    ("memory ran out", r"Out of memory: Killed process|Memory cgroup out of memory: Killed process"),
    ("the graphics card hung or was reset", r"GPU HANG|\bi915\b.*\b(?:[Rr]esetting|hang|hung|stuck)\b|\bxe\b.*\b(?:reset|hang|hung)\b|amdgpu.*(?:timeout|GPU reset|ring .* hung)|NVRM: Xid|nouveau.*(?:fault|timeout)"),
    ("the processor was too hot", r"temperature.* above threshold|cpu clock.* throttled"),
    ("a program was stuck in the kernel", r"blocked for more than \d+ seconds|soft lockup|hard LOCKUP|rcu.*stall"),
    ("a hardware error", r"\[Hardware Error\]|Machine check events logged"),
    ("a disk error", r"I/O error, dev|nvme.*(?:I/O.*timeout|controller is down|reset controller)|BTRFS (?:error|critical)"),
    ("the camera failed", r"uvcvideo.*(?:[Ff]ail|error|-\d+\))"),
)
UNITS = r"^(?:grassfield-[\w-]+|wayland-wm@.*|pipewire[\w-]*|wireplumber|xdg-desktop-portal[\w-]*|app-.*(?:chrom|firefox|brave|sanaga|zen|vivaldi|edge|helium|librewolf).*)\.(?:service|scope)$"
FAILED = re.compile(r"Failed with result '([\w-]+)'|(Scheduled restart job)|(A process of this unit has been killed by the OOM killer)|(did not answer)"
                    r"|(systemd-oomd killed)")
ENDED = re.compile(r"Journal stopped|systemd-shutdown|Reached target .*(?:Power|Reboot|Shut|Halt)|System is (?:rebooting|powering|halted)|The system will (?:reboot|power off)")


def output(*command, timeout=40):
    """-> what a command printed, or None (absent, too slow). journalctl and coredumpctl exit 1 when nothing matched."""
    try:
        done = subprocess.run(command, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, timeout=timeout, check=False,
                              env={**os.environ, "LC_ALL": "C"})
    except (OSError, subprocess.TimeoutExpired):
        return None
    return done.stdout.decode("utf-8", "replace")


def read(path):
    try:
        with open(ROOT + path, encoding="utf-8", errors="replace") as f:
            return f.read()
    except OSError:
        return ""


def rows(text):
    for line in (text or "").splitlines():
        try:
            row = json.loads(line)
        except ValueError:
            continue
        if isinstance(row, dict):
            yield row


def when(microseconds):
    return time.strftime("%d %b %H:%M", time.localtime(int(microseconds) / 1e6))


def message(row):
    said = row.get("MESSAGE")
    return bytes(said).decode("utf-8", "replace") if isinstance(said, list) else str(said or "")


# --- the last days ---------------------------------------------------------------------------------------------------------------------------
def starts(days):
    text = output("journalctl", "--list-boots", "--no-pager", "-o", "json")
    try:
        boots = [b for b in json.loads(text or "[]") if b["last_entry"] / 1e6 > time.time() - days * 86400]
    except (ValueError, KeyError, TypeError):
        boots = []
    if not boots:
        print("  the journal's list of starts could not be read")
        return
    for b in boots[-15:]:
        if b.get("index") == 0:
            how = "running now"
        else:
            last = output("journalctl", "-b", b["boot_id"], "-n", "300", "--no-pager", "-o", "cat")
            how = "not readable" if not last else "shut down" if ENDED.search(last) else "ENDED WITHOUT SHUTTING DOWN" + begun(b["boot_id"])
        print(f"  {when(b['first_entry'])} to {when(b['last_entry'])}: {how}")


def begun(boot):
    """Whether the end was under way: the computer was asked to stop and did not get there, or nothing announced it."""
    stops = output("journalctl", "-b", boot, "-n", "40", "--no-pager", "-o", "cat", "SYSLOG_IDENTIFIER=systemd") or ""
    n = sum(line.startswith(("Stopping ", "Stopped ", "Removed slice")) for line in stops.splitlines())
    return ", while it was stopping" if n > 5 else ", with no sign before"


def sessions(days):
    """The desktop's own starts and ends: the compositor's unit (uwsm's wayland-wm@), in the user's journal."""
    text = output("journalctl", "--user", "-t", "systemd", f"--since=-{days}d", "--no-pager", "-o", "json", "--output-fields=MESSAGE",
                  "-g", r"(?:Started|Stopping|Stopped) Main service for|wayland-wm@.*(?:Main process exited|Failed with result)")
    said = [(int(r.get("__REALTIME_TIMESTAMP", 0)), message(r)) for r in rows(text)]
    asked = died = ""
    for at, m in said[-60:]:
        if m.startswith("Started"):
            asked = died = ""
            print(f"  {when(at)}: started")
        elif m.startswith("Stopping"):
            asked = "asked to stop"
        elif "Main process exited" in m:
            died = ", ".join(re.findall(r"code=\w+|status=[\w/]+", m))
        elif m.startswith("Stopped") or "Failed with result" in m:
            if asked != "said":
                print(f"  {when(at)}: ended, " + (asked or "BY ITSELF") + (f" ({died})" if died else ""))
            asked = "said"
    if not said:
        print("  the user's journal says nothing of it")


def crashes(days):
    text = output("coredumpctl", "--no-pager", "--json=short", f"--since=-{days}d", "list")
    if text is None:
        print("  coredumpctl is not installed")
        return
    try:
        found = json.loads(text or "[]")
    except ValueError:
        found = []
    count, last = collections.Counter(), {}
    for c in found if isinstance(found, list) else []:
        try:
            name = signal.Signals(int(c.get("sig", 0))).name
        except ValueError:
            name = f"signal {c.get('sig')}"
        key = (os.path.basename(str(c.get("exe") or "unknown")), name)
        count[key] += 1
        last[key] = max(last.get(key, 0), int(c.get("time", 0)))
    for (program, name), n in count.most_common(15):
        print(f"  {program}: {name}, {n} times, the last on {when(last[(program, name)])}")
        # Where in its own code: the names of the functions, nothing of what it held.
        frames = re.findall(r"^\s*#\d+\s+0x[0-9a-f]+ (\S+) \(([^ )]+)", output("coredumpctl", "--no-pager", "-1", "info", program) or "", re.M)
        if frames:
            print("      in " + ", ".join(f"{f[:80]} ({os.path.basename(m)})" for f, m in frames[:6]))
    if not count:
        print("  none")


def kernel(days):
    everything = "|".join(f"(?:{p})" for _t, p in KERNEL)
    text = output("journalctl", "_TRANSPORT=kernel", f"--since=-{days}d", "--no-pager", "-o", "json", "--output-fields=MESSAGE", "-g", everything, "--case-sensitive=yes")
    said = [(int(r.get("__REALTIME_TIMESTAMP", 0)), message(r)) for r in rows(text)]
    found = False
    for title, pattern in KERNEL:
        own = [(at, m) for at, m in said if re.search(pattern, m)]
        if own:
            found = True
            print(f"  {title}: {len(own)} times, the last on {when(own[-1][0])}")
            # The same line with other numbers is the same line: the last of each.
            for m in list({re.sub(r"[0-9a-f]*\d[0-9a-f]*", "N", m): m[:150] for _at, m in own}.values())[-3:]:
                print(f"      {m}")
            if "stuck" in title and "hung" not in title:
                at = own[-1][0] / 1e6
                trace = output("journalctl", "_TRANSPORT=kernel", f"--since=@{at - 1:.0f}", f"--until=@{at + 2:.0f}", "--no-pager", "-o", "cat") or ""
                calls = re.findall(r"^\s+\??\s*([\w.]+)\+0x[0-9a-f]+/0x[0-9a-f]+(?: \[(\w+)\])?", trace, re.M)
                if calls:
                    print("      it waited in " + ", ".join(f + (f" ({m})" if m else "") for f, m in calls[:12]))
    if not found:
        print("  nothing" if output("journalctl", "_TRANSPORT=kernel", "-n", "1", "--no-pager", "-o", "cat") else "  the system's journal could not be read")


def services(days):
    text = output("journalctl", "--user", "-t", "systemd", "-t", "grassfield-shell-watchdog", f"--since=-{days}d", "--no-pager", "-o", "json",
                  "--output-fields=MESSAGE,USER_UNIT,_SYSTEMD_USER_UNIT", "-g", FAILED.pattern)
    count, last = collections.Counter(), {}
    for r in rows(text):
        unit = str(r.get("USER_UNIT") or r.get("_SYSTEMD_USER_UNIT") or "")
        m = FAILED.search(message(r))
        if not m or not re.match(UNITS, unit):
            continue
        # A scope's name ends with a number of its own: the program is what counts.
        key = (re.sub(r"[-@]\d+(?=\.)", "", unit), next(g for g in m.groups() if g).replace("Scheduled restart job", "started again")
               .replace("systemd-oomd killed", "closed because the apps waited too long for memory"))
        count[key] += 1
        last[key] = int(r.get("__REALTIME_TIMESTAMP", 0))
    for (unit, how), n in count.most_common(20):
        print(f"  {unit}: {how}, {n} times, the last on {when(last[(unit, how)])}")
    if not count:
        print("  nothing" if output("journalctl", "--user", "-n", "1", "--no-pager", "-o", "cat") else "  the user's journal could not be read")
    killed = [message(r) for r in rows(output("journalctl", "-u", "systemd-oomd", f"--since=-{days}d", "--no-pager", "-o", "json", "--output-fields=MESSAGE", "-g", "Killed "))]
    if killed:
        print(f"  systemd-oomd ended something {len(killed)} times")


# --- now ---------------------------------------------------------------------------------------------------------------------------------------
def kind(pid, name):
    """The name a process is counted under: a browser's by what they are for (its --type and --utility-sub-type), nothing else of the command."""
    # Chromium writes its helpers' command line again as one text: the arguments are told apart by spaces there.
    words = re.split(r"[\0 ]", read(f"/proc/{pid}/cmdline")[:20000])
    of = {k: next((w[len(k) + 1:] for w in words if w.startswith(k + "=")), "") for k in ("--type", "--utility-sub-type")}
    # utility: "video_capture.mojom.VideoCaptureService" -> "video_capture"
    what = " ".join(re.sub(r"[^\w-].*", "", v)[:30] for v in of.values() if v)
    return f"{name} ({what})" if what else name


def processes():
    """(pid, its start) -> [name, clock ticks]"""
    found = {}
    for entry in glob.glob(ROOT + "/proc/[0-9]*"):
        pid = os.path.basename(entry)
        head, _paren, tail = read(f"/proc/{pid}/stat").rpartition(")")
        fields = tail.split()
        if len(fields) > 19 and int(pid) != os.getpid():
            found[(pid, fields[19])] = [head.partition("(")[2], int(fields[11]) + int(fields[12])]
    return found


def pressure(what):
    m = re.search(r"some avg10=([\d.]+)", read(f"/proc/pressure/{what}"))
    return float(m.group(1)) if m else None


def number(path):
    text = read(path).strip()
    return int(text) if text.isdigit() else None


def moved():
    """What each program read from and wrote to the disk, in bytes: the person's own by process, the system's by service (its control group)."""
    found = collections.Counter()
    for entry in glob.glob(ROOT + "/proc/[0-9]*"):
        pid = os.path.basename(entry)
        text = read(f"/proc/{pid}/io")
        name = read(f"/proc/{pid}/comm").strip()
        for word, field in (("reads", "read_bytes"), ("writes", "write_bytes")):
            m = re.search(rf"^{field}: (\d+)", text, re.M)
            if m:
                found[(kind(pid, name), word, pid)] = int(m.group(1))
    for path in glob.glob(ROOT + "/sys/fs/cgroup/system.slice/*/io.stat"):
        unit = path.split("/")[-2]
        for field, word in (("rbytes", "reads"), ("wbytes", "writes")):
            # One device is another's: a disk, and the encrypted volume on it. The largest is the whole.
            found[(unit, word, "")] = max((int(n) for n in re.findall(rf"\b{field}=(\d+)", read(path[len(ROOT):]))), default=0)
    return found


def disks():
    """disk -> [requests, ms they took in all, MB, ms at work], since the start."""
    found = {}
    for path in glob.glob(ROOT + "/sys/block/*/stat"):
        name, f = path.split("/")[-2], [int(n) for n in read(path[len(ROOT):]).split()]
        if len(f) > 10 and not re.match("loop|zram|dm-|ram|sr", name):
            found[name] = [f[0] + f[4], f[3] + f[7], (f[2] + f[6]) / 2048, f[9]]
    return found


def answer_ms():
    """How long the compositor takes to say its version (its own request socket, read only), in ms; None: not there or over 5 s."""
    path = os.path.join(os.environ.get("XDG_RUNTIME_DIR", ""), "hypr", os.environ.get("HYPRLAND_INSTANCE_SIGNATURE", "none"), ".socket.sock")
    at = time.monotonic()
    try:
        with socket.socket(socket.AF_UNIX) as s:
            s.settimeout(5)
            s.connect(path)
            s.sendall(b"version")
            s.recv(64)
    except OSError:
        return None
    return (time.monotonic() - at) * 1000


def span(values, unit, form="{:.0f}"):
    v = [x for x in values if x is not None]
    return f"{form.format(min(v))} to {form.format(max(v))} {unit}, on average {form.format(sum(v) / len(v))}" if v else "not readable"


def memory():
    f = {k: int(v) for k, v in re.findall(r"^(\w+):\s+(\d+) kB", read("/proc/meminfo"), re.M)}
    return f


def now(seconds):
    cpus = sorted(glob.glob(ROOT + "/sys/devices/system/cpu/cpu[0-9]*/cpufreq"))
    cut = lambda p: p[len(ROOT):]
    top_speed = max((number(cut(c) + "/cpuinfo_max_freq") or 0 for c in cpus), default=0) / 1000
    zones = [cut(z) for z in glob.glob(ROOT + "/sys/class/thermal/thermal_zone*") if re.search("x86_pkg|cpu|acpitz|TCPU", read(cut(z) + "/type"))]
    speed, heat, waits, free, answers, silent = [], [], {"cpu": [], "memory": [], "io": []}, [], [], 0
    first, before, disk0, t0 = processes(), moved(), disks(), time.monotonic()
    while time.monotonic() - t0 < seconds:
        # The fastest core: the one that works. The others rest.
        speed.append(max((number(cut(c) + "/scaling_cur_freq") or 0 for c in cpus), default=0) / 1000 or None)
        heat.append(max((number(z + "/temp") or 0 for z in zones), default=0) / 1000 or None)
        for what, seen in waits.items():
            seen.append(pressure(what))
        free.append(memory().get("MemAvailable", 0) / 1048576)
        ms = answer_ms()
        silent += ms is None
        answers.append(ms)
        time.sleep(1)
    passed, last, after = time.monotonic() - t0, processes(), moved()
    m = memory()
    hz = os.sysconf("SC_CLK_TCK")
    print(f"  processor: the fastest core at {span(speed, 'MHz')}, of {top_speed:.0f}; {os.cpu_count()} threads; heat {span(heat, 'degrees')}")
    print(f"  memory: {span(free, 'GB free', '{:.1f}')}, of {m.get('MemTotal', 0) / 1048576:.0f}; "
          f"swap {(m.get('SwapTotal', 0) - m.get('SwapFree', 0)) / 1048576:.1f} GB used of {m.get('SwapTotal', 0) / 1048576:.0f}")
    print("  time programs wait: " + "; ".join(f"{name} {span(waits[what], '%')}" for what, name in (("cpu", "for the processor"), ("memory", "for memory"), ("io", "for the disk"))))
    print("  the compositor " + (f"answers in {span(answers, 'ms', '{:.1f}')}" if silent < len(answers) else "was not found")
          + (f"; NO ANSWER {silent} times of {len(answers)}" if 0 < silent < len(answers) else ""))
    for name, end in disks().items():
        n, ms, mb, busy = (b - a for a, b in zip(disk0.get(name, end), end))
        print(f"  disk {name}: {n / passed:.0f} requests and {mb / passed:.1f} MB a second, {ms / n if n else 0:.1f} ms each, at work {busy / 10 / passed:.0f} % of the time")
    quota = [p for p in glob.glob(ROOT + "/sys/fs/btrfs/*/qgroups/enabled") if read(p[len(ROOT):]).strip() == "1"]
    if glob.glob(ROOT + "/sys/fs/btrfs/*-*"):
        print(f"  btrfs: quotas {'ON' if quota else 'off'}")
    io = collections.Counter()
    for (name, word, pid), n in after.items():
        io[(name, word)] += max(0, n - before.get((name, word, pid), n if not pid else 0))
    print("  most disk, in kB a second: " + (", ".join(f"{name} {word} {n / 1024 / passed:.0f}" for (name, word), n in io.most_common(10) if n / passed >= 1024) or "none") + ".")
    used, held = collections.Counter(), collections.Counter()
    for key, (name, ticks) in last.items():
        used[kind(key[0], name)] += max(0, ticks - (first[key][1] if key in first else 0))
        pss = re.search(r"^Pss:\s+(\d+) kB", read(f"/proc/{key[0]}/smaps_rollup"), re.M)
        if pss:
            held[kind(key[0], name)] += int(pss.group(1))
    print("  most processor, in % of one core: " + ", ".join(f"{n} {100 * t / hz / passed:.0f}" for n, t in used.most_common(12) if t) + ".")
    print("  most memory, in MB: " + ", ".join(f"{n} {k / 1024:.0f}" for n, k in held.most_common(8)) + ".")


def cards():
    found = []
    for card in sorted(glob.glob(ROOT + "/sys/class/drm/card[0-9]")):
        driver = os.path.basename(os.path.realpath(card + "/device/driver"))
        ids = [read(card[len(ROOT):] + "/device/" + n).strip().replace("0x", "") for n in ("vendor", "device")]
        found.append(f"{driver} {':'.join(ids)}")
    return ", ".join(found) or "none seen"


def main():
    parser = argparse.ArgumentParser(description="What a heavy site or app does to the computer.")
    parser.add_argument("--days", type=int, default=7, metavar="N", help="how far back crashes are read (default 7)")
    parser.add_argument("--seconds", type=int, default=30, metavar="N", help="how long the load is watched (default 30)")
    args = parser.parse_args()
    if not 1 <= args.days <= 60 or not 1 <= args.seconds <= 600:
        parser.error("--days is 1 to 60, --seconds 1 to 600")
    model = re.search(r"^model name\s*: (.+)$", read("/proc/cpuinfo"), re.M)
    print(f"Grassfield {read('/usr/share/grassfield/VERSION').strip() or 'not installed'}, {time.strftime('%Y-%m-%d %H:%M')}, kernel {os.uname().release}")
    print(f"{model.group(1).strip() if model else 'processor unknown'}; graphics {cards()}; profile {(output('powerprofilesctl', 'get') or 'unknown').strip()}, "
          + ("on battery" if any(read(p[len(ROOT):]).strip() == "Discharging" for p in glob.glob(ROOT + "/sys/class/power_supply/BAT*/status")) else "on mains"))
    for title, part in ((f"The computer's starts, last {args.days} days", starts), ("The desktop's sessions", sessions), ("Programs that crashed", crashes), ("What the kernel said", kernel),
                        ("Services of the session that failed", services)):
        print(f"\n{title}:", flush=True)
        part(args.days)
    print(f"\nNow, for {args.seconds} seconds (leave the call open):", flush=True)
    now(args.seconds)
    return 0


if __name__ == "__main__":
    sys.exit(main())
