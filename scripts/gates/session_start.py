#!/usr/bin/env python3
"""Gate P5: time from the shell's launch to "usable menu bar and Dock", from the user journal.

  journalctl --user -b 0 -o short-iso-precise --no-pager | session_start.py [--power mains|battery] [--max-s N]
  session_start.py FILE [--power mains|battery] [--max-s N]
  session_start.py --selftest

What is measured (ADR-0006, amendment of 2026-12-28; owner decision OD-1 of 2026-12-14): from the start of
grassfield-shell.service, the first one after each login (systemd's "Starting Grassfield shell (...)..." line, else its "Started" line,
else Quickshell's "Launching config" line), to the shell's "grassfield-shell: usable (...)" line (shell/platform/Usable.qml: the
menu bar of every output and the Dock of every output that shows one have drawn a first frame). A login is uwsm's "Starting
<compositor> and waiting while it is running..." line. Each login prints the total from the login too, and every phase, so time
moved to before the launch stays visible.

A login whose shell never became usable is reported, and is a failure only when it is the LAST one of the input. A shell started
again later in the same session is no login and no sample; one that ended and started again before it was usable counts from its
first launch, as the person waited.

Verdict (owner decision Q-166): PASS when the median of the samples is at most 4 s on mains in Balanced, 6 s on battery in Low Power
Mode. The journal does not say on which power a login was made: --power does, and without it the numbers are printed and there is NO
VERDICT (exit 2). --max-s N also compares with a bound of one's own: it is printed, and never changes the verdict.

Exit: 0 PASS, 1 FAIL, 2 no verdict or INCONCLUSIVE. Standard library only (python3 -I).
"""
import argparse
import re
import statistics
import sys
from datetime import datetime, timedelta

# The gate's budgets in seconds, by the power of the login (OD-1, Q-166). They change with ADR-0006, never alone.
BUDGET_S = {"mains": 4.0, "battery": 6.0}
POWER = {"mains": "on mains in Balanced", "battery": "on battery in Low Power Mode"}

STAMP = re.compile(r"^(\d{4}-\d\d-\d\dT\d\d:\d\d:\d\d(?:\.\d+)?[+-]\d\d:?\d\d)\s")
LOGIN = re.compile(r"uwsm\S*\[\d+\]: Starting .+ and waiting while it is running")
COMPOSITOR = re.compile(r"uwsm\S*\[\d+\]: All expected variables appeared")
# systemd names a unit by its description, by its name, or by both (StatusUnitFormat=); the watchdog and the failure counter,
# whose descriptions start alike, are not the shell.
UNIT = re.compile(r"systemd\[\d+\]: Start(?:ing|ed) (?:grassfield-shell\.service|(?:grassfield-shell\.service - )?Grassfield shell(?: \([^)]*\))?)\.{1,3}\s*$")
PROCESS = re.compile(r"\[(\d+)\]:.*Launching config: \"?[^\"]*/shell/shell\.qml")
LOADED = re.compile(r"\[(\d+)\]:.*Configuration Loaded")
ENTRANCE = re.compile(r"\[(\d+)\]:.*grassfield-shell: entrance \(")
USABLE = re.compile(r"\[(\d+)\]:.*grassfield-shell: usable")


def parse_stamp(text):
    m = STAMP.match(text)
    if not m:
        return None
    s = m.group(1)
    if re.search(r"[+-]\d{4}$", s):
        s = s[:-2] + ":" + s[-2:]
    try:
        return datetime.fromisoformat(s)
    except ValueError:
        return None


class Login:
    """One login: its moments, None when the journal does not hold them."""

    def __init__(self, at):
        self.at = at
        self.compositor = None
        self.unit = None
        self.processes = {}  # pid -> {"process", "loaded", "entrance"}
        self.first_process = None
        self.usable = None
        self.pid = None

    def moment(self, pid, name, t):
        self.processes.setdefault(pid, {}).setdefault(name, t)

    @property
    def launch(self):
        return self.unit or self.first_process

    @property
    def seconds(self):
        """The gate's figure: the launch to usable; None without both."""
        return (self.usable - self.launch).total_seconds() if self.usable and self.launch else None

    @property
    def total(self):
        return (self.usable - self.at).total_seconds() if self.usable else None

    @property
    def launches(self):
        """How many shell processes started before the session was usable."""
        return sum(1 for p in self.processes.values() if "process" in p)

    def phases(self):
        """-> [(what the time before this moment was, seconds)], the moments the journal does not hold left out."""
        own = self.processes.get(self.pid, {})
        out, last = [], self.at
        for label, t in (("login -> compositor ready", self.compositor), ("-> shell launched", self.launch),
                         ("-> shell's process runs", own.get("process")), ("-> configuration loaded", own.get("loaded")),
                         ("-> entrance", own.get("entrance")), ("-> usable", self.usable)):
            if t is not None and t >= last:
                out.append((label, (t - last).total_seconds()))
                last = t
        return out


def logins(lines):
    """-> the logins of a journal, oldest first."""
    out = []
    now = None  # the login whose session is not usable yet
    for line in lines:
        t = parse_stamp(line)
        if t is None:
            continue
        if LOGIN.search(line):
            now = Login(t)
            out.append(now)
        elif now is None:
            continue
        elif COMPOSITOR.search(line):
            now.compositor = now.compositor or t
        elif UNIT.search(line):
            now.unit = now.unit or t
        elif m := PROCESS.search(line):
            now.first_process = now.first_process or t
            now.moment(m.group(1), "process", t)
        elif m := LOADED.search(line):
            now.moment(m.group(1), "loaded", t)
        elif m := ENTRANCE.search(line):
            now.moment(m.group(1), "entrance", t)
        elif m := USABLE.search(line):
            now.usable, now.pid = t, m.group(1)
            now = None
    return out


def verdict(found, power=None, trial=None):
    """-> (exit code, text) for the logins of a journal, all made on `power` ("mains", "battery", or None: not known)."""
    secs = [x.seconds for x in found if x.seconds is not None]
    if not found:
        return 2, "INCONCLUSIVE: no login (uwsm's start line) in the input"
    unfinished = found[-1].usable is None
    if not secs:
        if unfinished:
            return 2, "INCONCLUSIVE: a login but no 'grassfield-shell: usable' line after it (a shell without the marker, or it never became usable)"
        return 2, "INCONCLUSIVE: the session became usable but the journal does not say when the shell was launched"
    med = statistics.median(secs)
    text = f"{len(secs)} login(s), from the shell's launch to usable: median {med:.2f} s, slowest {max(secs):.2f} s"
    if unfinished:
        return 1, f"FAIL: the last login never reached 'usable'; earlier: {text}"
    if trial is not None:
        text += f"; {'within' if med <= trial else 'over'} the {trial:g} s asked for with --max-s, which is not the gate's budget"
    if power is None:
        budgets = ", ".join(f"{BUDGET_S[p]:g} s {POWER[p]}" for p in BUDGET_S)
        return 2, f"MEASURED, NO VERDICT: {text} (the budget is {budgets}: say which with --power)"
    need = f"(needs a median <= {BUDGET_S[power]:g} s {POWER[power]})"
    return (0, f"PASS: {text} {need}") if med <= BUDGET_S[power] else (1, f"FAIL: {text} {need}")


def report(found):
    """The lines printed for the logins, before the verdict."""
    out = []
    for x in found:
        at = x.at.isoformat(timespec="milliseconds")
        if x.usable is None:
            out.append(f"P5: login {at}: never usable")
            continue
        own = f"{x.seconds:.2f} s" if x.seconds is not None else "unknown (no launch line in the journal)"
        out.append(f"P5: login {at}: from the shell's launch to usable {own}; from the login {x.total:.2f} s")
        out.extend(f"      {label:<27} {s:6.2f} s" for label, s in x.phases())
        if x.launches > 1:
            out.append(f"      the shell started {x.launches} times before it was usable")
    return out


def selftest():
    fails = []
    cases = 0

    def expect(name, got, want):
        nonlocal cases
        cases += 1
        if got != want:
            fails.append(f"{name}: got {got!r}, want {want!r}")

    t0 = datetime.fromisoformat("2026-12-14T01:20:15.597+01:00")

    def journal(rows, start=t0):
        return [f"{(start + timedelta(seconds=s)).isoformat(timespec='microseconds')} host {text}" for s, text in rows]

    login = "uwsm_hyprland.desktop[898]: Starting hyprland.desktop and waiting while it is running..."
    unit = "Grassfield shell (menu bar, Dock, notifications, polkit agent)"  # its Description=, which tests/shell/gates.sh reads from the unit itself
    usable = "qs[1424]:  INFO qml: grassfield-shell: usable (menu bar and Dock drawn on 1 output(s))"
    # The first login of rc14 on the owner's laptop, phase by phase (docs/release-quality/11-LIVE-MEASUREMENTS-RC14.md section 2),
    # with the security process beside the shell: its lines are not the shell's.
    rc14 = [(0, login), (4.41, "uwsm_hyprland.desktop[898]: All expected variables appeared in activation environment."),
            (5.45, "systemd[888]: Started Grassfield security process (the lock, idle, the sleep inhibitor, the polkit agent and the password sheets)."),
            (5.59, f"systemd[888]: Starting {unit}..."), (5.62, f"systemd[888]: Started {unit}."),
            (5.65, 'qs[1406]:  INFO: Launching config: "/usr/share/grassfield/shell/security.qml"'),
            (5.91, 'qs[1424]:  INFO: Launching config: "/usr/share/grassfield/shell/shell.qml"'),
            (10.56, "qs[1406]:  INFO: Configuration Loaded"), (15.04, "qs[1424]:  INFO: Configuration Loaded"),
            (17.73, "qs[1424]:  INFO qml: grassfield-shell: entrance (ready)"), (18.05, usable)]
    found = logins(journal(rc14))
    expect("one login", len(found), 1)
    expect("counted from the shell's launch", round(found[0].seconds, 2), 12.46)
    expect("the total from the login is kept", round(found[0].total, 2), 18.05)
    expect("every phase, the shell's own process", [round(s, 2) for _l, s in found[0].phases()], [4.41, 1.18, 0.32, 9.13, 2.69, 0.32])
    expect("the report names both figures", "launch to usable 12.46 s; from the login 18.05 s" in report(found)[0], True)
    expect("a line per phase", len(report(found)), 7)

    quick = [(0, login), (5, f"systemd[888]: Started {unit}."), (8.5, usable)]
    slow = [(0, login), (5, f"systemd[888]: Started {unit}."), (10.5, usable)]
    two = logins(journal(quick) + journal(slow, t0 + timedelta(days=1)))
    expect("two logins", [round(x.seconds, 2) for x in two], [3.5, 5.5])
    expect("a power not known: no verdict, however fast", verdict(two[:1])[0], 2)
    expect("a power not known: it says so", "NO VERDICT" in verdict(two)[1] and "median 4.50 s" in verdict(two)[1] and "--power" in verdict(two)[1], True)
    expect("a bound of one's own is no verdict", verdict(two, trial=60)[0], 2)
    expect("but it is compared", "within the 60 s" in verdict(two, trial=60)[1] and "over the 1 s" in verdict(two, trial=1)[1], True)
    expect("a median of 4.5 s fails on mains (4 s, Q-166)", (verdict(two, "mains")[0], "<= 4 s on mains" in verdict(two, "mains")[1]), (1, True))
    expect("and passes on battery in Low Power Mode (6 s)", (verdict(two, "battery")[0], "<= 6 s on battery" in verdict(two, "battery")[1]), (0, True))
    exact = [(0, login), (5, f"systemd[888]: Started {unit}."), (9, usable)]
    expect("4 s to the hundredth passes on mains", verdict(logins(journal(exact)), "mains")[0], 0)
    expect("over 6 s fails on battery", verdict(logins(journal([*exact[:2], (11.01, usable)])), "battery")[0], 1)
    expect("a bound of one's own never changes the verdict", (verdict(two, "mains", trial=60)[0], verdict(two, "battery", trial=1)[0]), (1, 0))

    never = logins(journal(quick) + journal(quick[:2], t0 + timedelta(days=1)))
    expect("the last login never usable fails, whatever the power", (verdict(never)[0], verdict(never, "battery")[0]), (1, 1))
    expect("an earlier one never usable does not", verdict(logins(journal(quick[:2]) + journal(quick, t0 + timedelta(days=1))))[0], 2)
    expect("it is printed", "never usable" in report(never)[-1], True)
    expect("an empty journal is inconclusive", verdict([])[0], 2)
    expect("a login alone is inconclusive", verdict(logins(journal(quick[:2])))[0], 2)

    crash = [(0, login), (5, f"systemd[888]: Started {unit}."), (5.2, 'qs[10]:  INFO: Launching config: "/usr/share/grassfield/shell/shell.qml"'),
             (7, f"systemd[888]: Started {unit}."), (7.2, 'qs[11]:  INFO: Launching config: "/usr/share/grassfield/shell/shell.qml"'),
             (9, "qs[11]:  INFO: Configuration Loaded"), (10, usable.replace("1424", "11"))]
    one = logins(journal(crash))
    expect("a shell that started twice counts from its first launch", round(one[0].seconds, 2), 5.0)
    expect("and the report says it started twice", "started 2 times" in report(one)[-1], True)
    again = logins(journal(quick + [(900, f"systemd[888]: Started {unit}."), (903, usable)]))
    expect("a shell started again later is no sample", [round(x.seconds, 2) for x in again], [3.5])

    for form in (f"systemd[888]: Started grassfield-shell.service - {unit}.", "systemd[888]: Started grassfield-shell.service."):
        expect(f"systemd's other form: {form}", round(logins(journal([(0, login), (5, form), (8, usable)]))[0].seconds, 2), 3.0)
    for other in ("systemd[888]: Started grassfield-shell-watchdog.service - Grassfield shell watchdog.", "systemd[888]: Started Grassfield shell failure counter (stops a crash loop).",
                  f"app[7]: Started {unit}."):
        expect(f"not the shell's launch: {other}", verdict(logins(journal([(0, login), (5, other), (8, usable)])))[0], 2)
    expect("without systemd's line, the process's own", round(logins(journal([(0, login), *[r for r in rc14 if "systemd" not in r[1]][1:]]))[0].seconds, 2), 12.14)

    # +0200 without a colon, as older journalctl prints it
    expect("offset without colon", parse_stamp("2026-10-23T00:30:54.619011+0200 x") is not None, True)
    expect("usable before any login is ignored", logins(journal([(0, usable)])), [])
    if fails:
        print("\n".join("FAIL: " + f for f in fails))
        return 1
    print(f"session_start selftest: PASS ({cases} cases)")
    return 0


def main(argv):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("file", nargs="?")
    ap.add_argument("--power", choices=sorted(BUDGET_S), help="the power every login read was made on: mains in Balanced, or battery in Low Power Mode")
    ap.add_argument("--max-s", type=float, default=None)
    ap.add_argument("--selftest", action="store_true")
    args = ap.parse_args(argv)
    if args.selftest:
        return selftest()
    if args.file:
        with open(args.file, encoding="utf-8", errors="replace") as f:
            lines = f.read().splitlines()
    else:
        lines = sys.stdin.read().splitlines()
    found = logins(lines)
    for line in report(found):
        print(line)
    code, text = verdict(found, args.power, args.max_s)
    print(f"P5 startup: {text}")
    return code


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
