# Day-6 status: reconcile ranges, recovery shot (QEMU/TCG, not real hardware)

> Day-7 revision note: the ranges below are the Day-6 values. Day 7
> committed six more transcripts (notably the timeline replay phase:
> 238.0 ms worst, 126 ms recovery) and recomputed: failfast worst
> 105.9-135.5 ms over 10 runs, replay worst 144.4-238.0 ms over 6
> demo runs, 3-7 errors over 10 runs, recovery 40-126 ms over 16
> incidents, blocked 8.09-8.37 s over 7 runs. See
> `docs/day7-status.md`.

Docs + one new script; `src/`, existing tests untouched. No runs were
repeated to improve numbers; every figure below comes from a committed
log/CSV or a run performed and committed today.

## Old vs new ranges (with provenance)

| Figure | Old (Day-5) | New (Day-6) | Min from | Max from |
|--------|-------------|-------------|----------|----------|
| Failfast worst | 105.9-108.9 ms (3 runs) | 105.9-135.5 ms (6 runs) | run B 105.9 (`docs/day3-status.md`) | verify 135.5 (`bench/data/demo-verify.log`) |
| Replay worst | 144.4-155.0 ms (3 runs) | 144.4-231.9 ms (5 runs) | run C 144.4 (`docs/day3-status.md`) | run 4 231.9 (`bench/data/demo-run4-replay.csv`) |
| Failfast errors/run | 3-4 | 3-7 | runs B/C (`docs/day3-status.md`) | verify 7 (`bench/data/demo-verify.log`) |
| Recovery | 40-94 ms | 40-126 ms | tests/demos (`m5-test.log`, `docs/day3-status.md`) | Day-4 suite re-run 1, 126 (`docs/day4-status.md`) |
| Direct blocked (8 s hold) | 8.09 s | 8.09-8.37 s (6 runs) | baseline + runs 2/3 | verify 8.37 (`bench/data/demo-verify.log`) |
| Worst observed overall | 146.9 ms (T-05) | 231.9 ms (run-4 replay) | — | `bench/data/demo-run4-replay.csv` |

Per-run values behind the demo ranges (failfast err/max, replay
err/max): A 4/108.6 + 0/146.0, B 3/105.9 + 0/155.0, C 3/108.9 +
0/144.4 (`docs/day3-status.md`); timeline 5/116.7 + replay phase
not saved (`bench/data/timeline-failfast.csv`); verify 7/135.5 +
0/147.1 (`bench/data/demo-verify.log`); run 4 6/112.0 + 0/231.9
(`bench/data/demo-run4-*.csv`). Recovery values: tests 40-64,
demos A-C 40-50, T8 73, timeline 94, run 4 108/115, verify
125/42, Day-4 suite re-run 1 up to 126. Blocked values: baseline
8.09, demos A/B/C 8.10/8.09/8.09, verify 8.37, run 4 8.22 (8 s
hold each; the call lasts as long as WE hold the backend).

## Decisions and deviations

- `bench/data/demo-verify.log` committed and included. Day 5 had
  excluded it *only* because it was uncommitted; committing it
  removes that reason, so its values (135.5 ms, 7 errors, 125 ms
  recovery, 8.37 s blocked) enter the ranges. Its exclusion note
  in `docs/day5-status.md` now carries a Day-6 update.
- Recovery max is 126, not 125: committed `docs/day4-status.md`
  records "demo recoveries measured 94-126 ms" on a noisy host
  (suite re-run 1). No fuller log of that run was kept.
- Timeline failfast CSV (116.7 ms, 5 errors) is committed, so it
  counts; its replay phase was never saved, so replay spans 5
  runs, failfast 6.
- Blocked range is 8.09-8.37 s across 6 runs (baseline + 3 Day-3
  + verify + run 4), not "~8.1-8.2": the verify run measured
  8.37 s on an 8 s hold. Same wording rule kept (hold, not
  inherent latency).
- `demo-timed.log` (today's timed transcript) was deleted and no
  longer exists anywhere; it is NOT reconstructed. Its numbers
  cross-check three ways (run-4 CSVs + incident logs recovered
  from the guest, cheatsheet quotes, task statement) and the
  cheatsheet now discloses the deletion.
- Historical docs (`docs/day2-status.md`, `docs/day3-status.md`,
  `docs/day4-status.md`, `bench/baseline.md`, `bench/B1.md`) keep
  their as-then numbers; `docs/day5-status.md` keeps its values
  under a Day-6 revision note. Only live claims (README,
  architecture, diagrams, captions, cheatsheet) were updated.

## Task 1: evidence committed (`7e00eaf`)

Guest `/tmp/demo-ff.log` + `/tmp/demo-re.log` still present with
exactly the run-4 content (recovery=108/115); same-day CSVs
verified by worst value (8.22 s, 112.0 ms/6 err, 231.9 ms/0 err)
before commit as `bench/data/demo-run4-*`. Plus
`bench/data/demo-verify.log` (see above).

## Task 2: ranges updated (`86dd08b`)

README (lead, guarantee paragraph, all captions), architecture
Mermaid + source note, both hand SVGs + PNGs (resvg, inspected),
timeline caption + PNG (caption shortened to fit after a first
try clipped), day5 revision note. Mermaid change is label text
only; no structural edit, render check deferred to GitHub.

## Task 3: recovery shot (`8ea08a3`)

`scripts\recovery-shot.bat` + `tests/recovery-shot.sh`: same proxy
options as demo phase 2, `pidin` before/after, ~200 calls, SUMMARY,
incident line, `tetherctl report`, cleanup. 3/3 runs identical in
structure (errors 4/6/5, max 121.3/116.5/120.1 ms, recovery
71/103/85 ms; proxy PID stable, backend renumbered each time). A
4th timing run measured ~24 s wall. Transcript of run 1:
`bench/data/recovery-shot-run1.log`. Longest line 111 chars.

## Task 4: cheatsheet (`a19df6e`)

Scratch `pidin` block replaced by the script + exact command +
real output; edit plan added as section 7 (~12/~30/~22 s demo
cuts + recovery-shot take); transcript-deletion disclosed; 118-char
claim re-cited to committed `demo-verify.log`; stale 8.09 fixed.

## Could not trace (left out)

- Fault-injection instant, respawn/init split, setsid cause:
  unchanged from Day 4/5, still not in any stored data.
- Day-4 suite 126 ms recovery: only the day4-status sentence
  survives (no raw log); cited as such.
- Mermaid render after the label edit: not re-rendered locally
  (no mermaid-cli); text-only change, verify on GitHub.
