#!/usr/bin/env python3
"""The ten-minute check of a published candidate: does what a person clicks appear at once, and is it slower than before?

  python3 -I ten-minutes.py [--openings N] [--no-play] [--days N]

One file, the standard library, no source tree: the owner runs it on the installed session, on mains in Balanced, then on battery in
Low Power Mode (owner decision Q-164; docs/testing/gates.md, "The ten-minute check"). It takes a little over a minute, during
which nobody touches the computer. It prints:
  - the start of this boot's session: from the shell's launch to "grassfield-shell: usable" (gate P5's figure; just gate-startup gives
    every phase). It says so when the computer has not been restarted since the update: that start is an earlier version's;
  - Apps and Search opened N times (default 10), timed by the shell itself ("open->visible": from the request it received to the first
    frame drawn) and from outside ("asked->answered": from the moment this program asked to the shell's answer, which also counts a
    shell too busy to answer; the start of the qs program that carries the request is in it);
  - how often the shell's own limits held it back or stopped it: its cgroup's counters, since it started and during the openings;
  - what the programs the shell started and that have ended cost since it started (the work of a login: GF-RQ-401);
  - the programs that used the processor most during ten quiet seconds;
  - two versions side by side: the same openings by an earlier version on the same power, when this check ran on it, and everyday use
    over the last days (30), version by version.
What it does: opens and closes Apps and Search, and writes two lines to the user's journal ("grassfield-ten-minutes: begin", "end"), so the next
version's check finds this one's openings. It changes no setting, sends nothing and writes no file. It prints no window title, file
name or search text: durations, counts and the names of running programs.

It ends with a verdict, by the thresholds the owner set (Q-166, ADR-0006): the start within 4 s on mains in Balanced and 6 s on battery in Low
Power Mode; 95 % of the openings of Apps, and of Search, within 300 ms on both (an opening that did not show is not within); and no surface
"slower" than in the earlier version, a median more than a fifth and more than 20 ms above. On another power there is no verdict.
Exit: 0 PASS, 1 FAIL, 2 NO VERDICT (a part was not measured, another power, --no-play; the reason is printed) or usage.
Test hooks: GRASSFIELD_TEN_ROOT prefixes /proc, /sys and /usr/share; GRASSFIELD_TEN_PAUSE scales the pauses (0 to 1);
GRASSFIELD_POWER_SUPPLY, as in scripts/gates/lib.sh (tests/shell/ten_minutes.sh).
"""
import argparse
import json
import os
import re
import subprocess
import sys
import time

ROOT = os.environ.get("GRASSFIELD_TEN_ROOT", "")
TAG = "grassfield-ten-minutes"
UNIT = "grassfield-shell.service"
SURFACES = (("apps", "Apps"), ("search", "Search"))
VERSION = re.compile(r"grassfield-shell: started, version (\S+)")
LAUNCH = re.compile(r"^Start(?:ing|ed) (?:grassfield-shell\.service|(?:grassfield-shell\.service - )?Grassfield shell(?: \([^)]*\))?)\.{1,3}$")
USABLE = "grassfield-shell: usable"
TIMED = re.compile(r"grassfield-shell: (apps open->visible|search open->visible|apps search->frame|search keystroke->results) (\d+) ms")
# The owner's thresholds (Q-166). They change with ADR-0006, never alone.
START_S = {("mains", "balanced"): 4.0, ("battery", "power-saver"): 6.0}
SHOWN_MS, SHOWN_SHARE = 300, 0.95
MARK = re.compile(r"^" + TAG + r": (?:begin (\S+) (\S+)|end)$")


def pause(seconds):
    try:
        scale = min(1.0, max(0.0, float(os.environ.get("GRASSFIELD_TEN_PAUSE", "1"))))
    except ValueError:
        scale = 1.0
    time.sleep(seconds * scale)


def output(*command, timeout=60, fine=(0,)):
    """-> what a command printed, or None (absent, too slow, or an exit code that is not `fine`)."""
    try:
        done = subprocess.run(command, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, timeout=timeout, check=False)
    except (OSError, subprocess.TimeoutExpired):
        return None
    return done.stdout.decode("utf-8", "replace") if done.returncode in fine else None


def read(path):
    try:
        with open(ROOT + path, encoding="utf-8", errors="replace") as f:
            return f.read()
    except OSError:
        return ""


# --- the power, as gate_power reads it (scripts/gates/lib.sh) -------------------------------------------------------------------
def power():
    """-> ("mains" | "battery" | "unknown", the profile)."""
    folder = os.environ.get("GRASSFIELD_POWER_SUPPLY") or ROOT + "/sys/class/power_supply"
    line = battery = discharging = False

    def value(supply, name):
        try:
            with open(os.path.join(folder, supply, name), encoding="utf-8") as f:
                return f.read().strip()
        except OSError:
            return ""

    for supply in sorted(os.listdir(folder)) if os.path.isdir(folder) else []:
        if value(supply, "scope") == "Device" or value(supply, "present") == "0" or not value(supply, "type"):
            continue
        if value(supply, "type") == "Battery":
            battery = True
            discharging = discharging or value(supply, "status") == "Discharging"
        elif value(supply, "online") == "1":
            line = True
    source = "mains"
    if battery and discharging:
        source = "unknown" if line else "battery"
    elif battery and not line:
        source = "unknown"
    return source, (output("powerprofilesctl", "get", timeout=10) or "").strip() or "unknown"


def power_text(condition):
    source = {"mains": "on mains", "battery": "on battery"}.get(condition[0], "mains or battery unclear")
    profile = {"balanced": "Balanced", "power-saver": "Low Power Mode", "performance": "Performance"}.get(condition[1], "profile " + condition[1])
    return f"{source}, {profile}"


# --- the journal ----------------------------------------------------------------------------------------------------------------
class Run:
    """One start of the shell: a process and what it logged."""

    def __init__(self, boot, pid):
        self.boot, self.pid = boot, pid
        self.version = None
        self.launch = self.usable = None
        self.first_of_boot = False
        self.timed = []  # (seconds since the epoch, what, ms, the played condition or None)

    @property
    def start(self):
        return self.usable - self.launch if self.usable and self.launch else None


def entries(text):
    for line in text.splitlines():
        try:
            e = json.loads(line)
        except ValueError:
            continue
        message = e.get("MESSAGE")
        if isinstance(message, list):  # journald's form for a message with control characters
            try:
                message = bytes(message).decode("utf-8", "replace")
            except (TypeError, ValueError):
                continue
        try:
            yield int(e["__REALTIME_TIMESTAMP"]) / 1e6, e.get("_BOOT_ID", ""), e.get("_PID", ""), str(message or "").strip()
        except (KeyError, ValueError):
            continue


def runs_of(text):
    """-> the shell's starts in a journal (journalctl -o json), oldest first."""
    found, launches, booted = {}, {}, set()
    played = {}  # boot -> the condition between a "begin" and its "end"
    for at, boot, pid, message in entries(text):
        mark = MARK.match(message)
        if mark:
            played[boot] = (mark.group(1), mark.group(2)) if mark.group(1) else None
            continue
        if LAUNCH.match(message):
            launches.setdefault(boot, at)
            continue
        if "grassfield-shell: " not in message:
            continue
        key = (boot, pid)
        run = found.get(key)
        if run is None:
            run = found[key] = Run(boot, pid)
            run.launch = launches.pop(boot, None)
            run.first_of_boot = boot not in booted
            booted.add(boot)
        version, timed = VERSION.search(message), TIMED.search(message)
        if version:
            run.version = version.group(1)
        elif USABLE in message:
            run.usable = run.usable or at
        elif timed:
            run.timed.append((at, timed.group(1), int(timed.group(2)), played.get(boot)))
    return list(found.values())


def journal(*since):
    pattern = "grassfield-shell: (started, version|usable|(apps|search) (open|search|keystroke)->)|^Start(ing|ed) .*[Gg]rassfield.shell|^" + TAG + ": "
    # Exit 1 with -g: nothing matched.
    return output("journalctl", "--user", "-o", "json", "--output-fields=MESSAGE,_PID,_BOOT_ID", "--no-pager", *since, "-g", pattern, "--case-sensitive=yes",
                  "USER_UNIT=" + UNIT, "+", "_SYSTEMD_USER_UNIT=" + UNIT, "+", "SYSLOG_IDENTIFIER=" + TAG, fine=(0, 1))


def read_runs(args, complete):
    """-> (the journal's text or None, the shell's starts). A line may reach the journal seconds after what it says, on a computer whose
    disk is busy: read again until `complete(runs)`, for ten seconds at most."""
    for left in range(10, -1, -1):
        text = journal("--since", f"-{args.days}d")
        runs = [r for r in runs_of(text or "") if r.version]
        if left == 0 or text is None or complete(runs):
            return text, runs
        pause(1)


def mark(text):
    try:
        subprocess.run(["systemd-cat", "-t", TAG, "echo", f"{TAG}: {text}"], stdin=subprocess.DEVNULL, timeout=10, check=False)
    except (OSError, subprocess.TimeoutExpired):
        pass


# --- numbers ----------------------------------------------------------------------------------------------------------------------
def middle(values):
    s = sorted(values)
    n = len(s)
    return (s[n // 2] if n % 2 else (s[n // 2 - 1] + s[n // 2]) / 2) if n else None


def p95(values):
    s = sorted(values)
    return s[max(0, -(-len(s) * 95 // 100) - 1)] if s else None


def times(values):
    return f"median {middle(values):.0f} ms, 95 % within {p95(values):.0f} ms, slowest {max(values):.0f} ms ({len(values)})" if values else "not measured"


def cell(values, unit="ms"):
    if not values:
        return "-"
    return f"{middle(values):.1f} s ({len(values)})" if unit == "s" else f"{middle(values):.0f} / {p95(values):.0f} ({len(values)})"


def table(rows):
    widths = [max(len(r[i]) for r in rows) for i in range(len(rows[0]))]
    for r in rows:
        print("  " + "  ".join(c.ljust(w) for c, w in zip(r, widths)).rstrip())


# --- the shell and its limits -------------------------------------------------------------------------------------------------------
def shell_unit():
    out = output("systemctl", "--user", "show", "-p", "MainPID", "-p", "ControlGroup", "-p", "NRestarts", UNIT, timeout=10) or ""
    return dict(line.split("=", 1) for line in out.splitlines() if "=" in line)


def counters(group):
    """The unit's cgroup: how often a limit held the shell back or stopped it."""
    found = {}
    for name in ("cpu.stat", "memory.events"):
        for line in read(f"/sys/fs/cgroup{group}/{name}").splitlines():
            key, _space, value = line.partition(" ")
            if value.strip().isdigit():
                found[key] = int(value)
    return found


def limits_text(c):
    if not c:
        return "not readable"
    return (f"processor quota {c.get('nr_throttled', 0)} times ({c.get('throttled_usec', 0) / 1e6:.1f} s), "
            f"memory ceiling {c.get('high', 0)} times, killed for memory {c.get('oom_kill', 0)} times")


# --- the programs ---------------------------------------------------------------------------------------------------------------------
def program(name):
    """The name a program is counted under. The kernel's workers ("kworker/u32:8-btrfs-endio-write") are named after their work of the
    moment: that work is what says something, not the worker."""
    worker = re.match(r"kworker/[^-+]*(?:[-+](.+))?$", name)
    return ("kernel: " + worker.group(1) if worker.group(1) else "kernel worker") if worker else name


def processor_times():
    """(pid, when it started) -> (name, clock ticks used). The kernel gives a number again, and a process may take another name."""
    found = {}
    try:
        pids = [p for p in os.listdir(ROOT + "/proc") if p.isdigit()]
    except OSError:
        return found
    for pid in pids:
        text = read(f"/proc/{pid}/stat")
        head, _paren, tail = text.rpartition(")")
        fields = tail.split()
        if len(fields) > 19 and int(pid) != os.getpid():
            found[(pid, fields[19])] = (program(head.partition("(")[2]), int(fields[11]) + int(fields[12]))
    return found


def ended_programs(pid):
    """What the programs the shell started and that have ended used: (seconds of one core, seconds since the shell began), or None."""
    fields = read(f"/proc/{pid}/stat").rpartition(")")[2].split()
    up = read("/proc/uptime").split()
    if len(fields) < 20 or not up:
        return None
    hz = os.sysconf("SC_CLK_TCK")
    return (int(fields[13]) + int(fields[14])) / hz, max(0.0, float(up[0]) - int(fields[19]) / hz)


def busiest(before, after, seconds):
    """-> [(share of one core in %, name, how many processes)], the busiest first."""
    hz = os.sysconf("SC_CLK_TCK")
    names = {}
    for process, (name, ticks) in after.items():
        used = ticks - (before[process][1] if process in before else 0)
        total, count = names.get(name, (0, 0))
        names[name] = (total + max(0, used), count + 1)
    return sorted(((100 * t / hz / seconds, name, count) for name, (t, count) in names.items() if t > 0), reverse=True)


# --- the openings --------------------------------------------------------------------------------------------------------------------------
def play(pid, openings):
    """Opens and closes each surface; -> (when the first was asked, {surface: [ms from each request to its answer]}). Apps answers open
    and close; Search only toggle."""
    def ask(*words):
        at = time.monotonic()
        output("qs", "ipc", "--pid", pid, "call", *words, timeout=20)
        return (time.monotonic() - at) * 1000

    since, answered = time.time(), {}
    for surface, _name in SURFACES:
        opening, closing = ("open", "close") if surface == "apps" else ("toggle", "toggle")
        for _ in range(openings):
            answered.setdefault(surface, []).append(ask(surface, opening))
            pause(2.0)  # a slow opening is what this looks for: time to show
            ask(surface, closing)
            pause(0.7)
    return since, answered


def shown(runs, pid, surface, since):
    """The openings of `surface` that the running shell timed after `since`, in ms."""
    return [ms for r in runs if r.pid == pid for at, what, ms, _p in r.timed if what == surface + " open->visible" and at >= since]


def of(runs, what, version=None, played=None, everyday=False):
    return [ms for r in runs if version in (None, r.version) for _at, w, ms, p in r.timed
            if w == what and (p is None if everyday else p == played)]


def compared(new, old):
    a, b = middle(new), middle(old)
    if a is None or b is None:
        return ""
    if a > b * 1.2 and a - b > 20:
        return "slower"
    return "faster" if b > a * 1.2 and b - a > 20 else "the same"


def verdict(condition, changed, start, openings, asked, earlier, slower):
    """-> (exit code, the lines to print). `start`: seconds, or why it is not known; `openings`: {name: [ms]} of the `asked` ones of each;
    `earlier`: the version compared with, or None; `slower`: the names slower than in it."""
    if condition not in START_S:
        return 2, [f"NO VERDICT: {power_text(condition)}. The thresholds are for mains in Balanced, and for battery in Low Power Mode."]
    if changed:
        return 2, ["NO VERDICT: the power changed during the openings. Run it again."]
    limit, parts = START_S[condition], []
    if isinstance(start, str):
        parts.append((None, f"the start: {start}"))
    else:
        parts.append((start <= limit, f"the start: {start:.1f} s (at most {limit:g} s)"))
    for name, ms in openings.items():
        if ms:
            within = sum(1 for one in ms if one <= SHOWN_MS)
            parts.append((within >= SHOWN_SHARE * asked, f"{name}: {within} of {asked} openings within {SHOWN_MS} ms (needs {100 * SHOWN_SHARE:.0f} %)"))
        else:
            parts.append((None, f"{name}: no opening was measured"))
    if earlier:
        parts.append((not slower, f"against {earlier}: " + (" and ".join(slower) + (" are" if len(slower) > 1 else " is") + " slower" if slower else "nothing is slower")))
    lines = [f"  {'no verdict' if ok is None else 'PASS' if ok else 'FAIL':<10}  {text}" for ok, text in parts]
    if any(ok is False for ok, _text in parts):
        return 1, lines + ["FAIL: this is corrected before anything else is built on this version."]
    if any(ok is None for ok, _text in parts):
        return 2, lines + ["NO VERDICT: a part was not measured."]
    return 0, lines + ["PASS"]


def main():
    parser = argparse.ArgumentParser(description="The ten-minute check of a published Grassfield candidate.")
    parser.add_argument("--openings", type=int, default=10, metavar="N", help="how many times each of Apps and Search is opened (default 10)")
    parser.add_argument("--no-play", action="store_true", help="open nothing: only what the journal already holds")
    parser.add_argument("--days", type=int, default=30, metavar="N", help="how far back everyday use is read (default 30)")
    args = parser.parse_args()
    if not 1 <= args.openings <= 100 or not 1 <= args.days <= 365:
        parser.error("--openings is 1 to 100, --days 1 to 365")

    version = read("/usr/share/grassfield/VERSION").strip()
    unit = shell_unit()
    pid = unit.get("MainPID", "0")
    if not version or not pid.isdigit() or pid == "0":
        print("Nothing to measure: " + ("no running grassfield-shell.service" if version else "Grassfield is not installed here") + ". Run this inside the Grassfield session.")
        return 2
    condition = power()
    print(f"Grassfield {version}, {power_text(condition)}, {time.strftime('%Y-%m-%d %H:%M')}")
    model = re.search(r"^model name\s*: (.+)$", read("/proc/cpuinfo"), re.M)
    print(f"{model.group(1).strip() if model else 'processor unknown'}, {os.cpu_count()} threads")
    since, answered, before, group = 0, {}, {}, unit.get("ControlGroup", "")
    if not args.no_play:
        print(f"Do not touch the computer for about {round(15 + args.openings * 6)} seconds.", flush=True)
        pause(2)
    first, t0 = processor_times(), time.monotonic()
    pause(10)
    busy = busiest(first, processor_times(), max(0.001, time.monotonic() - t0))
    if not args.no_play:
        before = counters(group)
        mark(f"begin {condition[0]} {condition[1]}")
        pause(0.5)
        try:
            since, answered = play(pid, args.openings)
            after, changed = counters(group), power() != condition
            text, runs = read_runs(args, lambda found: all(len(shown(found, pid, s, since)) >= args.openings for s, _n in SURFACES))
        finally:
            mark("end")
    else:
        after, changed = counters(group), False
        text, runs = read_runs(args, lambda _found: True)
    if text is None:
        print("The user's journal could not be read (journalctl --user): no time below.")
    here = [r for r in runs if r.pid == pid]
    now = here[-1] if here else Run("", pid)

    print()
    first_run = next((r for r in runs if r.boot == now.boot and r.first_of_boot), None)
    start = first_run.start if first_run and first_run.start is not None else "not in the journal"
    if first_run and first_run.start is not None and first_run.version != version:
        start = "this version has not started the session yet: restart the computer, log in, and run this again"
        print(f"Start of {version}: not measured, the computer has not been restarted since the update (this session began with {first_run.version}, "
              f"in {first_run.start:.1f} s). Restart it, log in, and run this again.")
    else:
        print("Start of this session, from the shell's launch to usable: "
              + (start if isinstance(start, str) else f"{start:.1f} s"))
    openings, earlier, slower = {}, None, []
    if not args.no_play:
        for surface, name in SURFACES:
            own = openings[name] = shown(runs, pid, surface, since)
            missing = args.openings - len(own)
            print(f"{name}, open->visible: {times(own)}" + (f"; {missing} of {args.openings} did not show" if missing > 0 else ""))
            print(f"{name}, asked->answered: {times(answered.get(surface, []))}")
        if changed:
            print("The power changed during the openings: run it again.")
    print(f"The shell's limits since it started: {limits_text(after)}; restarted by systemd {unit.get('NRestarts', '?')} times")
    if before and after:
        print("The shell's limits during the openings: " + limits_text({k: after[k] - before.get(k, 0) for k in after}))
    ended = ended_programs(pid)
    print("Programs the shell started and that have ended: "
          + (f"{ended[0]:.1f} s of processor in {ended[1] / 60:.0f} minutes" if ended else "not readable"))
    print("Busiest programs over ten quiet seconds, in % of one core: "
          + (", ".join(f"{name}{f' x{count}' if count > 1 else ''} {share:.1f}" for share, name, count in busy[:8]) or "none"))

    order = list(dict.fromkeys(r.version for r in runs))
    same_power = [v for v in order if v != version and any(of(runs, s + " open->visible", v, condition) for s, _n in SURFACES)]
    print()
    if same_power and not args.no_play:
        old = earlier = same_power[-1]
        print(f"The same check, {power_text(condition)}: median / 95 % in ms (openings)")
        rows = [["", old, version, ""]]
        for surface, name in SURFACES:
            a, b = of(runs, surface + " open->visible", old, condition), of(runs, surface + " open->visible", version, condition)
            rows.append([name + " open->visible", cell(a), cell(b), compared(b, a)])
            if rows[-1][3] == "slower":
                slower.append(name)
        table(rows)
    else:
        print(f"This check has not run on an earlier version {power_text(condition)}: the next candidate's will be compared with this one.")
    print()
    print(f"Everyday use, last {args.days} days, any power: median / 95 % in ms (how many)")
    rows = [["", "start", "Apps", "Search", "Search, a key to its results"]]
    for v in order:
        rows.append([v, cell([r.start for r in runs if r.version == v and r.first_of_boot and r.start is not None], "s")]
                    + [cell(of(runs, what, v, everyday=True)) for what in ("apps open->visible", "search open->visible", "search keystroke->results")])
    if len(rows) > 1:
        table(rows)
    else:
        print("  nothing in the journal")
    print()
    if args.no_play:
        print("NO VERDICT: nothing was opened (--no-play).")
        return 2
    code, lines = verdict(condition, changed, start, openings, args.openings, earlier, slower)
    print(f"Verdict, {power_text(condition)}:")
    print("\n".join(lines))
    return code


if __name__ == "__main__":
    sys.exit(main())
