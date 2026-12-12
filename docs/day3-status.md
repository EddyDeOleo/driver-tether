# Day-3 status: demo path, honest measurements, submission readiness

Core frozen (no `src/tether-i2c` / `src/backend-i2c` changes all day).
All timings QEMU/TCG, not real hardware.

## Per-task results

| Task | Result | Evidence |
|------|--------|----------|
| T1 guarantee reframe | DONE `80aba2b` | README "Measured bound" + "Error semantics"; day2-status D-framed |
| T2 B1 overhead | DONE `f8aca1f` | `bench/B1.md`, `bench/data/b1-*.csv`, `bench/{clockres,b1cycles}.c`, `bench/b1.sh` |
| T3 baseline | DONE `109cc19` | `bench/baseline.md`, `bench/data/baseline-blocked.csv`, `bench/baseline.sh` |
| T4 demo | DONE `59bc46f` | `tests/demo.sh`, `scripts/demo.bat`, 3 consecutive runs (below) |
| T5 plots | DONE `3affe34` | `bench/plot_latency.py`, `bench/requirements.txt`, `bench/plots/*.png`, `bench/data/demo-*.csv` |
| T6 clean clone | DONE `f7687bc` | fresh clone: build green, `RUN_ALL-PASS` in-suite incl. fixed T-14 |
| T7 submission | DONE `9666060` | README (why-QNX, arch, evidence, limits, license) + `docs/architecture.md` |
| T8 tetherctl | DONE `f5653b7` | `src/tetherctl/`, `tests/test-t8.sh` standalone T8-PASS |

## T1: guarantee, restated

Every measured call returned within **D = 500 ms**; worst observed
146.9 ms (T-05). Per-test worst: T-03 105.5, T-04 5.1, T-05 146.9,
T-14 113.2, T-01 4.9, T-06 1.4, T-07 104.9 ms. J = 500 ms kept only
as internal test tolerance (assert budget D+J). Error semantics table
added to README, grounded in `main.c`/`tether.h` and measured errnos,
including the open()-blocked EAGAIN quirk.

## T2: B1 numbers

3 rounds x 2000 paced (100 Hz) interleaved calls per path, 0 errors:

| Path | Mean (3 rounds) | p50 range | p99 range |
|------|-----------------|-----------|-----------|
| Direct /dev/i2c1 | ~404 us | 348-351 us | 902-916 us |
| Proxy /dev/i2c0 | ~2152 us | 1833-2125 us | 3738-3865 us |

Proxy overhead ~1.75 ms (means) / ~1.67 ms (p50); unpaced
`ClockCycles` corroboration: 196 vs 1652 us (gap ~1.46 ms).
Clock: `clock_getres` reports 1 ms but all 200000 consecutive
`clock_gettime` deltas were nonzero (436 ns floor), so sub-ms
percentiles are meaningful. `ClockCycles` verified in SDK
(`x86_64/neutrino.h:32`, rate from `SYSPAGE_ENTRY(qtime)->
cycles_per_sec`, `sys/syspage.h:537/123`); `QTIME_FLAG_GLOBAL_
CLOCKCYCLES` NOT set (caveat noted in B1.md). Overhead dominated by
the per-call backend open (two resmgr round trips); deliberately not
optimized. Full method/caveats: `bench/B1.md`.

## T3: baseline

Direct client, backend held 8 s (`slay -h`/`-u`): one call blocked
8.09 s then completed rc=0, errors=0, same backend PID before/after,
nothing restarted. Limits stated in `bench/baseline.md` (one client,
one stopped backend, not every driver/fault).

## T4: demo runs (3 consecutive, all EXIT 0, same structure)

| Run | Direct max | Failfast (err/max/rec) | Replay (err/max/rec) |
|-----|-----------|------------------------|----------------------|
| 1 | 8.10 s | 4 / 108.6 ms / 45 ms | 0 / 146.0 ms / 42 ms |
| 2 | 8.09 s | 3 / 105.9 ms / 42 ms | 0 / 155.0 ms / 50 ms |
| 3 | 8.09 s | 3 / 108.9 ms / 44 ms | 0 / 144.4 ms / 40 ms |

No run differed in structure; only TCG noise (3 vs 4 failfast
errors). Run 1 exposed a cosmetic bug (multi-line pid display;
`pidof` lists threads) fixed with `head -1` before runs 2-3.
CSVs from run 3 feed the T5 plots (plot titles match run-3 numbers).

## T5: plots

`bench/plots/latency-failfast.png` (spike 108.9 ms, 3 red error dots,
D=500 ms line far above) and `latency-replay.png` (spike 144.4 ms,
0 errors), both titled "QNX 8.0 x86_64 - QEMU 11.1.0 TCG".
Failfast PNG visually inspected for legibility.

## T6: clean clone

- Clone to fresh `$env:TEMP\dt-clean`: OK.
- `scripts\make-all.bat all` per README: green, warning-free.
- `scripts\make-all.bat test`: **RUN_ALL-PASS** (all 11 tests, first
  in-suite run of the fixed T-14). Key numbers match Day 2: T-03 max
  105.1 ms rec 42 ms; T-04 max 9.5 ms rec 44 ms; T-05 errors=0 max
  146.1 ms rec 42 ms.
- README gaps found and fixed (`f7687bc`): copy-paste-unsafe `& ::`
  bat comments -> numbered steps; missing prereqs (VM started, SSH
  key); missing suite duration (~30 min); missing demo command; stale
  `D+J` line and stale "plots out of scope" line.

## T7: submission

- `docs/architecture.md`: committed, grounded in
  `tether.h`/`watch.c`/`main.c`.
- README: why-QNX paragraph, ASCII as-built diagram, QNX evidence
  section (`posix_spawn` call site verified in `sup.c`; suite-log
  uname claim corrected to session-verified `uname -a`), Limitations
  additions (TimerTimeout rationale, measured-only setsid note, SEND
  quirk, EAGAIN-vs-ETIMEDOUT), QNX Everywhere license note.
- DDK verdict: QNX's "I2C DDK" web section defers to the BSP guide's
  I2C chapter for "the I2C framework"; BSP docs (local install + web)
  name `libi2c-master` as the provided single-threaded resmgr
  framework library and `<hw/i2c.h>` as its public header — but no
  statement ties these artifacts to "the DDK" as a deliverable, and
  no separate DDK package is installed. Careful wording kept
  (no "built with the DDK"), now with precise citations.
- License: MIT in `LICENSE.txt` (acceptable name); GitHub About-panel
  detection cannot be verified from here — user checks manually.
- `docs/SRS-DriverTether.md`: not provided by user; not created.

## T8: tetherctl (optional, done)

Minimal `tetherctl report <logfile>` (`src/tetherctl/`, wired into
`make-all.bat` build/deploy): prints a table (SEQ/TYPE/OP/A/D/
RECOVERY/OUTCOME/T) plus a count line; `--help` exits 0, unreadable
file exits 1. Standalone `tests/test-t8.sh` against a real one-hang
incident log: T8-PASS (table row `0 ATTEMPT_TIMEOUT 0xc0140507 ...
73 0 ...`, "1 incident(s)"). `run_all.sh` left frozen.

## Open issues / nits

- Stale code comment [`tether.h:67`](https://github.com/EddyDeOleo/driver-tether/blob/07e4e674367027c66eb44f1f8b755c8fe89d1324/src/tether-i2c/tether.h#L67) ("replay arrives in M4"; replay is
  implemented). Core frozen, so left untouched; one-word fix welcome.
- `slay -h <pid> && echo held` prints nothing on success (observed in
  T3: hold worked, echo missing); scripts use `; echo` instead.
  Cosmetic, cause not investigated.
