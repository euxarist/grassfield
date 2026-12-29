# Ten-minute check: 1.0.0-rc18, on battery, Low Power Mode, after a restart

- taken by: the owner, on the laptop of `docs/release-quality/06-HARDWARE-COMPATIBILITY.md`, with the check of `main` at ada885492
- date: 2026-12-29T11:01Z (12:01 there)
- result: MEASURED, no verdict (no threshold is set)
- on mains: not taken yet
- other work going on: `npm ci`, 1.8 cores, and the disk's encryption that follows it

As it was printed:

```text
Grassfield 1.0.0-rc18, on battery, Low Power Mode, 2026-12-29 12:01
Intel(R) Core(TM) i5-10400H CPU @ 2.60GHz, 8 threads

Start of this session, from the shell's launch to usable: 2.8 s
Apps, open->visible: median 119 ms, 95 % within 153 ms, slowest 153 ms (10)
Apps, asked->visible: median 265 ms, 95 % within 540 ms, slowest 540 ms (10)
Search, open->visible: median 42 ms, 95 % within 59 ms, slowest 59 ms (11)
Search, asked->visible: median 121 ms, 95 % within 2151 ms, slowest 2151 ms (10)
The shell's limits since it started: processor quota 0 times (0.0 s), memory ceiling 0 times, killed for memory 0 times; restarted by systemd 0 times
The shell's limits during the openings: processor quota 0 times (0.0 s), memory ceiling 0 times, killed for memory 0 times
Busiest programs over ten quiet seconds, in % of one core: npm ci 175.8, ..., kworker/u32:11-kcryptd-253:0-1 19.3, localsearch-ext 18.0, ...

Everyday use, last 30 days, any power: median / 95 % in ms (how many)
              start       Apps            Search        Search, a key to its results
  1.0.0-rc16  17.3 s (2)  238 / 305 (8)   94 / 475 (4)  106 / 395 (15)
  1.0.0-rc17  -           327 / 854 (3)   -             -
  1.0.0-rc18  2.8 s (1)   255 / 444 (17)  71 / 83 (5)   114 / 260 (7)
```

What it says:

- **rc18 starts in 2.8 s**, one start, on battery: rc16 took 17.3 s (two starts). It is inside the 3 to 4 s aimed at (OD-1).
- Apps and Search show within 153 ms and 59 ms, beside a program that keeps nearly two cores busy: under the 300 ms the plan proposes.
- The shell met none of its limits.
- In everyday use Apps still takes 444 ms for 95 % of its openings: the first one after a while builds the surface again. GF-RQ-203 shortens it, after rc18.
- **localsearch reads documents on battery**, 18 % of a core, which ADR-0027 (amendment 3) says it does not. Its version 3.12 ignores the setting: amendment 4,
  branch `claude/focused-meitner-amlo8l-battery-index`.

What it does not say:

- The "asked->visible" lines, the 2151 ms among them, are not to be read: they pair a request with the hour its line reached the journal, and this disk was busy.
  The corrected check measures the answer itself (`20261229T064300Z-ten-minutes-rc18-battery.md` says the fault).
- The start on mains, and a second start.
