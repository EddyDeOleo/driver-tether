# Day-4 status: documentation and evidence pass (QEMU/TCG, not real hardware)

Docs + host scripts only, except the Task-3 comment-only `tether.h` fix
(rebuilt + full suite re-run). No product behavior changed.

## Per-task results

| Task | Result | Evidence |
|------|--------|----------|
| T1 arch diagrams | DONE `51ade15` | `docs/architecture.md` (3 Mermaid + source notes), `docs/img/architecture.svg`, README embed |
| T2 timeline figure | DONE `d9bf629`+`8678f01` | `bench/plot_timeline.py`, `bench/data/timeline-{ff.log,failfast.csv}`, `bench/plots/timeline-single-fault.png` |
| T3 README upgrades | DONE `4ca8419` | README (finding, matrix, excerpt, validation, next steps, ranges) + [`tether.h:67`](https://github.com/EddyDeOleo/driver-tether/blob/07e4e674367027c66eb44f1f8b755c8fe89d1324/src/tether-i2c/tether.h#L67) fix; suite re-run 2 RUN_ALL-PASS |
| T4 final checks | DONE (see notes) | link check LINKS-OK; LICENSE MIT 1080 B; fresh clone build `[all] OK` |

## T1 notes

- All three Mermaid blocks rendered with `@mermaid-js/mermaid-cli`
  (valid syntax); hand SVG rasterized with resvg at 1920x1080 and
  visually inspected (two label-collision fixes applied).
- Every box/arrow/number traced: states [`tether.h:74-77`](https://github.com/EddyDeOleo/driver-tether/blob/07e4e674367027c66eb44f1f8b755c8fe89d1324/src/tether-i2c/tether.h#L74-L77),
  transitions [`sup.c:113`](https://github.com/EddyDeOleo/driver-tether/blob/07e4e674367027c66eb44f1f8b755c8fe89d1324/src/tether-i2c/sup.c#L113)/[`177-178`](https://github.com/EddyDeOleo/driver-tether/blob/07e4e674367027c66eb44f1f8b755c8fe89d1324/src/tether-i2c/sup.c#L177-L178)/[`304`](https://github.com/EddyDeOleo/driver-tether/blob/07e4e674367027c66eb44f1f8b755c8fe89d1324/src/tether-i2c/sup.c#L304)/[`313-327`](https://github.com/EddyDeOleo/driver-tether/blob/07e4e674367027c66eb44f1f8b755c8fe89d1324/src/tether-i2c/sup.c#L313-L327)/[`379`](https://github.com/EddyDeOleo/driver-tether/blob/07e4e674367027c66eb44f1f8b755c8fe89d1324/src/tether-i2c/sup.c#L379),
  [`watch.c:104-119`](https://github.com/EddyDeOleo/driver-tether/blob/07e4e674367027c66eb44f1f8b755c8fe89d1324/src/tether-i2c/watch.c#L104-L119),
  [`main.c:385-388`](https://github.com/EddyDeOleo/driver-tether/blob/07e4e674367027c66eb44f1f8b755c8fe89d1324/src/tether-i2c/main.c#L385-L388);
  numbers from `m5-test.log` (T-03 105.5 ms, T-05
  146.9 ms, recovery 41-47 ms, one T-14 run 64 ms).
- Cross-check vs old diagram: no `gitdiagram` reference exists
  anywhere in the repo (searched) — nothing to move or remove. The
  old in-repo ASCII was correct but coarse (no faultforge/tetherctl
  roles, no pool/watchdog/supervisor breakdown, no spike content and
  no tetherctl claim at all). The new diagrams add exactly those
  roles, with "`tetherctl` reads the file only" explicit.
- `tetherctl controls the proxy`: NOT in any repo artifact; the new
  docs state the opposite with the source (`src/tetherctl/` opens
  only the log file path argument).

## T2 notes

- Fresh demo run (EXIT 0) supplied the pair: incident
  `t=24082236ms ATTEMPT_TIMEOUT recovery=94ms` + 2000-row CSV.
- Same-clock axis: incident ms and CSV ns are both CLOCK_MONOTONIC.
- NOT in stored data (listed in the figure, not drawn):
  fault-injection instant (first call > 20 ms marked instead, labeled
  exactly that way); respawn-done / init-done split (only the 94 ms
  total is drawn). `bench/requirements.txt` already pinned
  matplotlib 3.9.2; no change needed.
- Follow-up commit `8678f01`: `*.log` gitignore had swallowed the
  incident log; added `!bench/data/*.log` exception and committed it.

## T3 notes

- README: "Design finding" (S3 cites from the V-2 row of
  `docs/day1-findings.md`), "Test matrix" (12 rows, results from
  day2/day3 status), QNX evidence excerpt ([`main.c:346-347`](https://github.com/EddyDeOleo/driver-tether/blob/07e4e674367027c66eb44f1f8b755c8fe89d1324/src/tether-i2c/main.c#L346-L347) verbatim
  + demo pid lines, labeled `pidof.sh`-over-`pidin`, reproducible via
  `scripts\demo.bat`), "Validation before building" (S1-S5),
  "Next steps" (one line, Pi 5, no dates), demo-run ranges
  (failfast 105.9-108.9 ms, replay 144.4-155.0 ms, via
  `docs/day3-status.md`).
- [`tether.h:67`](https://github.com/EddyDeOleo/driver-tether/blob/07e4e674367027c66eb44f1f8b755c8fe89d1324/src/tether-i2c/tether.h#L67) stale "(replay arrives in M4)" fixed (comment only;
  `git diff` shows exactly one comment line, no behavior change).
- Suite re-run 1 after the fix: 11/12 PASS, T-06-FAIL by test race —
  probe got the right error (rc=11) but took 118.3 ms (≈A) instead of
  < 50 ms, i.e. it rode the watchdog path because the hold loop lost
  the race and the first recovery completed (noisy host: this run's
  demo recoveries measured 94-126 ms vs 40-50 ms typical). Standalone
  re-run of `test-t06.sh` on the same binaries: T-06-PASS, probe
  0.47 ms. Product behavior correct in both cases (EAGAIN, within D).
- Suite re-run 2 (confirmation): **RUN_ALL-PASS**, all 12 tests
  (T-06 probe 0.46 ms). The comment fix is behavior-neutral; the
  re-run 1 T-06 miss stands documented as a test race + host noise.

## T4 notes

- Doc-link checker over README + 6 docs: LINKS-OK (covers the new
  SVG embed). `LICENSE.txt` (MIT, 1080 B) at root; user checks
  GitHub's About panel manually.
- Fresh clone `$env:TEMP\dt-day4`: SVG present + valid XML, README
  build steps green (`[all] OK`, warning-free). Actual GitHub page
  rendering (SVG + Mermaid) cannot be verified from here.

## Reported, not changed (needs a decision)

- Same stale "(replay arrives/in M4)" phrasing also sits in
  [`src/tether-i2c/main.c:8`](https://github.com/EddyDeOleo/driver-tether/blob/07e4e674367027c66eb44f1f8b755c8fe89d1324/src/tether-i2c/main.c#L8)
  (header comment) and [`main.c:47`](https://github.com/EddyDeOleo/driver-tether/blob/07e4e674367027c66eb44f1f8b755c8fe89d1324/src/tether-i2c/main.c#L47)
  (`--help` text). Task 3.7 scoped the fix to [`tether.h:67`](https://github.com/EddyDeOleo/driver-tether/blob/07e4e674367027c66eb44f1f8b755c8fe89d1324/src/tether-i2c/tether.h#L67); the
  other two are untouched — including `--help` user-visible text.
  One-line fixes each, if wanted.
- `tests/test-t06.sh` has a hold-loop-vs-respawn race: if the first
  recovery slips through between loop iterations, the probe rides
  the watchdog path (~A ms, still EAGAIN) instead of the instant
  path (< 50 ms gate). First miss in 4+ full runs, only on a very
  noisy host. Suggested hardening (not applied, Day-4 is docs):
  confirm stuck-RECOVERING (incident log shows no completion, or a
  second trigger still slow) before firing the graded probe.

## Could not trace (left out)

- Raw `pidin` before/after blocks for a product recovery: no stored
  log contains verbatim `pidin` output (logs carry `pidof.sh`-derived
  pid lines). README quotes those lines and names the mechanism
  instead of showing `pidin` output.
- Fault-injection and respawn/init-split timestamps for the timeline
  (see T2 notes).
