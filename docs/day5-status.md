# Day-5 status: README-ready visuals (QEMU/TCG, not real hardware)

Docs/host only; `src/` and the guest untouched (one deliberate
exception: none — no code changed at all today).

## Per-task results

| Task | Result | Evidence |
|------|--------|----------|
| T1 sequence diagram | DONE `3f72c1a` | `docs/img/sequence-hang-recovery.svg` + `.png` (1920x1080, inspected); `docs/architecture.md` range fix |
| T2 comparison card | DONE `34cced3` | `docs/img/comparison-card.svg` + `.png` (inspected) |
| T3 plots | DONE `ff59191` | pre-existing two-panel + compare verified; label wording + timeline note; 4 PNGs regen + inspected |
| T4 README integration | DONE `c634182` | README sections + captions; Devpost PNG set in `docs/img/` (10 files); paths verified |
| T5 stale comments | REPORTED ONLY | [`main.c:8`](https://github.com/EddyDeOleo/driver-tether/blob/07e4e674367027c66eb44f1f8b755c8fe89d1324/src/tether-i2c/main.c#L8) + [`main.c:47`](https://github.com/EddyDeOleo/driver-tether/blob/07e4e674367027c66eb44f1f8b755c8fe89d1324/src/tether-i2c/main.c#L47) still stale; no fix, no suite (awaiting user) |

## Sources for every number shown

> Day-6 revision note: the ranges below are the Day-5 values. Day 6
> recommitted the evidence (`bench/data/demo-run4-*`,
> `bench/data/demo-verify.log`) and recomputed every range; current
> figures are failfast worst 105.9-135.5 ms (6 runs), replay worst
> 144.4-231.9 ms (5 runs), 3-7 failfast errors/run, recovery 40-126
> ms, blocked 8.09-8.37 s. See `docs/day6-status.md`. (Day-7 update:
> replay max is 238.0 ms over 6 demo runs, ff/errors span 10 runs,
> blocked spans 7 runs. See `docs/day7-status.md`.)

- Failfast worst 105.9-108.9 ms, replay worst 144.4-155.0 ms:
  `docs/day3-status.md` demo table (runs 1-3), CSVs
  `bench/data/demo-{failfast,replay}.csv`.
- Failfast 3-4 EAGAIN errors/run, replay 0 errors: same demo table.
- Recovery 40-94 ms: tests 40-64 (`m5-test.log`: T-03 41-42, T-04
  40-44, T-05 42, T-14 47 + one 64), demos 40-50 (`docs/day3-status.md`),
  T8 73 (`docs/day3-status.md`), timeline run 94
  (`bench/data/timeline-ff.log`).
- Baseline 8 s hold / 8.09 s call / same PID: `bench/baseline.md` +
  `bench/data/baseline-blocked.csv` (row `166,...,8091947870,0`).
- Proxy overhead ~1.75 ms mean (404 vs 2152 us): `bench/B1.md`.
- A=100 ms, D=500 ms: product defaults ([`tether.h:65-66`](https://github.com/EddyDeOleo/driver-tether/blob/07e4e674367027c66eb44f1f8b755c8fe89d1324/src/tether-i2c/tether.h#L65-L66), `--help`).
- Plot worsts (108.9 / 144.4 ms): the plotted CSVs themselves
  (demo run 3); captions state the cross-run ranges.

## Cross-checks and fixes applied

- T1 vs `docs/architecture.md` Mermaid (b): the Mermaid said recovery
  "~40-50 ms (one T-14 run 64 ms)", missing the later T8 73 ms and
  timeline 94 ms values. Fixed the Mermaid + its source note to the
  full 40-94 ms range with per-log cites (same T1 commit).
- T3 audit: zoom panels, worst annotations, errno labels with
  "unmapped errno N" fallback, derived-window legend, compare figure,
  fonts 16/12, env string — ALL already existed (verified, not
  rebuilt). Only changes: label wording to the prescribed phrases
  ("rejected during recovery", "attempt timed out", "backend gone")
  and the timeline run-scope note.
- T4: all 7 referenced image paths verified present on disk.

## Deviations and disclosures

- Comparison card baseline wording: the task's parenthetical ("call
  completed 8.09 s after release") misreads on its own — the call
  lasted 8.09 s total and completed AT release. Card says "blocked
  call lasted 8.09 s, then rc=0", faithful to `baseline.md`.
- One uncommitted scratch log (`demo-verify.log`, gitignored) showed
  a 125 ms recovery under heavy host load; committed logs span
  40-94 ms. Reported here, excluded from the range with reason.
  (Day-6 update: that log is now committed as
  `bench/data/demo-verify.log`, so the exclusion reason no longer
  holds and its values — 135.5 ms failfast worst, 7 errors, 125 ms
  recovery, 8.37 s blocked — enter the Day-6 ranges.)
- Timeline note extends the prescribed sentence with the 64/73 ms
  sightings so no committed value is hidden; README caption carries
  the full breakdown.
- Devpost set duplicates `bench/plots/` PNGs into `docs/img/`
  (~600 KB total) deliberately, for one-folder gallery upload.

## Could not trace (left out)

- Nothing new today: every box/arrow/number above resolves to the
  cited file. Long-standing untraceables (raw `pidin` blocks,
  fault-injection instant, respawn/init split, setsid cause) remain
  as documented in `docs/day4-status.md`.
