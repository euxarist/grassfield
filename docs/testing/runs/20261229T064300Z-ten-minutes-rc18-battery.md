# Ten-minute check: 1.0.0-rc18, on battery, Low Power Mode

- taken by: the owner, on the laptop of `docs/release-quality/06-HARDWARE-COMPATIBILITY.md`, with the check of `main` at 38b3ce567
- date: 2026-12-29T06:43Z (07:43 there)
- result: MEASURED, no verdict (no threshold is set)
- on mains: not taken yet

As it was printed, without the busiest programs (below):

```text
Grassfield 1.0.0-rc18, on battery, Low Power Mode, 2026-12-29 07:43
Intel(R) Core(TM) i5-10400H CPU @ 2.60GHz, 8 threads

Start of this session, from the shell's launch to usable: 14.0 s
Apps, open->visible: median 121 ms, 95 % within 223 ms, slowest 223 ms (10)
Apps, asked->visible: median 280 ms, 95 % within 2907 ms, slowest 2907 ms (7); 3 of 10 did not show
Search, open->visible: median 60 ms, 95 % within 74 ms, slowest 74 ms (10)
Search, asked->visible: median 167 ms, 95 % within 782 ms, slowest 782 ms (10)
The shell's limits since it started: processor quota 0 times (0.0 s), memory ceiling 0 times, killed for memory 0 times; restarted by systemd 0 times
The shell's limits during the openings: processor quota 0 times (0.0 s), memory ceiling 0 times, killed for memory 0 times

Everyday use, last 30 days, any power: median / 95 % in ms (how many)
              start       Apps            Search        Search, a key to its results
  1.0.0-rc16  17.3 s (2)  238 / 305 (8)   94 / 475 (4)  106 / 395 (15)
  1.0.0-rc17  -           327 / 854 (3)   -             -
  1.0.0-rc18  -           299 / 444 (13)  83 / 83 (1)   61 / 69 (2)
```

What it says:

- Apps and Search, opened ten times each, all showed within 223 ms and 74 ms: under the 300 ms the plan proposes (section 6).
- The shell met none of its own limits, neither since it started nor during the openings. In rc16 it was stopped 429 times in 40 minutes (URR-076).
- In everyday use Apps takes longer, 299 ms and 444 ms for 95 %: these openings come after a time out of use, and the surface is built again.
  Faster than rc17 (three openings), slower than rc16 (eight), on any power: too few to conclude. GF-RQ-203 shortens this first opening.

What it does not say, three faults of the check, corrected the same day (`tests/shell/ten_minutes.sh`):

- **The start of 14.0 s is rc16's.** The table gives rc18 no start: the computer had not been restarted since the update. P5 of rc18 is not measured.
- **"3 of 10 did not show" is wrong**: the shell timed ten openings of ten. The check paired each request with the hour its line reached the journal, and
  lines came late. The two "asked->visible" lines have the same fault and say nothing.
- **The busiest programs were wrong**, and are left out: the kernel's workers, which change names, were given all they had used since the computer started
  (up to 2826 % of one core, on a processor of 8 threads). What else was running is not known.
