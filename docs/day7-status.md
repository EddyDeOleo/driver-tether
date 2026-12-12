# Day-7 status: documentation consistency pass (QEMU/TCG, not real hardware)

Docs only; `src/` and `tests/` untouched (no suite re-run; `src/`
unchanged since `07e4e67`). No new test results are claimed: every
figure below comes from a committed log/CSV, cited by file.

## What changed

- Rescued and committed six transcripts that were sitting as
  uncommitted scratch: `bench/data/demo-day3-run2.log`,
  `demo-day3-run3.log`, `demo-day4-timeline.log`,
  `recovery-shot-run2/3/4.log` (`87655e7`). The timeline transcript
  contained the replay phase Day 6 believed was never saved.
- Recomputed every range across all committed evidence (table
  below) and updated README, architecture, both diagram SVGs +
  PNGs, the timeline caption + PNG, the cheatsheet, `bench/baseline.md`,
  and day5/day6 revision notes (`2819119`, plus this doc).
- README: two new Limitations (idempotent-read policy assumption,
  proxy as single point of failure) and an "Adapting paths" note
  listing only the env overrides the scripts really support.

## Verdict on the four Day-6 ranges

- Failfast 105.9-135.5 ms: SUPPORTED. Min now backed by raw
  transcript (`demo-day3-run2.log`, was status-table only); max in
  `bench/data/demo-verify.log`. Now spans 10 runs (6 demo + 4
  recovery-shot), all inside the range.
- Replay 144.4-231.9 ms: MAX REFUTED. The recovered timeline
  transcript shows 238.0 ms (`demo-day4-timeline.log`). New range
  144.4-238.0 ms over 6 demo runs; overall worst is now 238.0 ms.
- Errors 3-7 per run: SUPPORTED (`demo-day3-run2/3.log`,
  `demo-verify.log`). Now spans 10 runs.
- Recovery 40-126 ms: SUPPORTED, backing upgraded. The 126 ms max
  was a `day4-status.md` sentence; it is now also a raw incident
  line (timeline replay, t=24135299). 16 committed incidents.

## Final ranges with sources

| Figure | Range | Runs | Min from | Max from |
|--------|-------|------|----------|----------|
| Failfast worst | 105.9-135.5 ms | 10 (6 demo + 4 recshot) | B 105.9 (`demo-day3-run2.log`) | verify 135.5 (`demo-verify.log`) |
| Replay worst | 144.4-238.0 ms | 6 demo | C 144.4 (`demo-day3-run3.log`, `demo-replay.csv`) | timeline 238.0 (`demo-day4-timeline.log`) |
| Errors/run (failfast) | 3-7 | 10 | B/C (`demo-day3-run2/3.log`) | verify 7 (`demo-verify.log`) |
| Recovery | 40-126 ms | 16 incidents | C replay 40 (`demo-day3-run3.log`) | timeline replay 126 (`demo-day4-timeline.log`; also day4 suite note) |
| Direct blocked (8 s hold) | 8.09-8.37 s | 7 | B 8.086 (`demo-day3-run2.log`) | verify 8.37 (`demo-verify.log`) |
| Worst observed overall | 238.0 ms | — | — | timeline replay (`demo-day4-timeline.log`) |

Per-run values: ff err/max — A 4/108.6, B 3/105.9, C 3/108.9,
T 5/116.7, V 7/135.5, R4 6/112.0, RS 4/121.3, 6/116.5, 5/120.1,
4/116.5; replay err/max — A 0/146.0, B 0/155.0, C 0/144.4,
T 0/238.0, V 0/147.1, R4 0/231.9; blocked s — baseline 8.09,
A 8.10, B 8.086, C 8.087, T 8.36, V 8.37, R4 8.22. Test-doc
records (T-03 105.5, T-05 146.9, T-14 max-of-maxes 113.2, T8
73 ms recovery) sit inside the ranges; T-14's 100.8 is a
min-of-per-client-maxes (different statistic, 8 concurrent
clients), not a run worst. T-05 hit 232.3 ms in the noisy
`day4-suite.log` (uncommitted), still below the 238.0 ms overall
worst. B1 healthy-path CSVs are a separate universe (no faults)
and stay in `bench/B1.md`.

## Stale-statement sweep

- "90-second video demo": no occurrence left in README/docs
  (fixed Day 6; only the frozen `tests/demo.sh` header keeps
  "~90 s", out of scope).
- `src/` file:line refs: all 22 are `07e4e67` permalinks since
  `33a4e20`; re-grepped, none remain unlinked. Remaining
  backtick `file:line` hits are SDK headers (`sys/neutrino.h`
  etc.), correctly untouched.
- "at most ~0.15 s" in `bench/baseline.md` was stale; now scoped
  to the T-05 M5 run with the true overall worst beside it.

## Could not trace (left out)

- Day-3 run A raw transcript was never kept; its values
  (108.6/4/45, 146.0/0/42, 8.10 s) survive only in the
  `docs/day3-status.md` table. No endpoint depends on it alone.
- `demo-timed.log` (run-4 host transcript) is still deleted; its
  numbers cross-check against the committed run-4 CSVs/logs.
- Fault-injection instant, respawn/init split, setsid cause:
  unchanged, still not in any stored data.
