![DriverTether: bounded recovery for hung QNX I2C drivers](docs/img/banner.jpeg)

# DriverTether

A supervisor for QNX I2C drivers. A proxy resource manager owns the public
device name and forwards transactions to a backend driver. In every
measured run, each client call returned within the total budget
**D = 500 ms** (worst observed 238.0 ms, QEMU/TCG) even when the backend
hangs or dies; the backend is recovered without a reboot, and incidents
are logged.

Built for the QNX Global Hackathon 2026. Day 1 validated the risky
assumptions with throwaway spikes (kept under `spikes/`); Day 2 built this
core. See `docs/day1-findings.md` and `docs/day2-status.md`.

## Codelab (45-60 minutes, hands-on)

New to QNX resource managers? Start here:
**[Keep your app alive when a QNX driver hangs: interpose, bound,
recover](docs/codelab/README.md)** — build a minimal resource manager,
interpose it over another by name, watch a `TimerTimeout` fail to rescue
a blocked client, and bound the wait by killing and respawning the
server. Every step runs on the real QNX 8.0 target with one command.

Why QNX: drivers here are ordinary user-space processes, so a supervisor
can hold a hung driver to a deadline by killing and respawning it without
a reboot; the proxy takes over the public device name through pathname
interposition (`resmgr_attach` with `_RESMGR_FLAG_BEFORE`); and client
calls are message passing, which gives the clean failure semantics the
proxy relies on (a dead server unblocks senders with ESRCH). Similar
supervision could be built elsewhere with enough plumbing; on QNX these
are the native primitives, so the design is small.

## How it works

![DriverTether component diagram: clients talk devctl to tether-i2c on the public node, which forwards per call to backend-i2c on the private node; faultforge.sh injects signals externally; tetherctl reads the incident log file offline.](docs/img/architecture.svg)

Sequence diagram of one hang recovery and the supervisor state machine:
`docs/architecture.md` (Mermaid, with per-element source notes).

![Hang recovery sequence: client devctl blocks, watchdog kills at A, ESRCH unblocks, supervisor respawns and replays --init, then the failfast or replay outcome.](docs/img/sequence-hang-recovery.svg)

*Hang recovery as built: forward blocks on the hung backend, watchdog
kills at A, ESRCH unblocks the forward, respawn + private-path wait +
`--init` replay restore HEALTHY, then the failfast (bounded error) or
replay (retry within D) outcome. Timestamps A=100 ms, D=500 ms;
recovery 40-126 ms across logs (`docs/day6-status.md`).*

- **Proxy** (`src/tether-i2c/`): fixed-size thread pool, per-attempt
  watchdog (deadline **A**, default 100 ms) over an in-flight table, and a
  supervisor thread (spawn, respawn, bounded path wait, `--init` replay).
  States: STARTING -> HEALTHY -> RECOVERING -> HEALTHY.
- **Detection**: hangs trip the watchdog (SIGKILL unblocks stuck forwards
  with ESRCH); deaths surface as ESRCH / failed opens on the next attempt.
  `TimerTimeout` is deliberately NOT used against the resource-manager
  backend: Day 1 proved the unblock pends on the hung server's ack, so a
  timeout never fires. The watchdog + SIGKILL design bounds every path.
- **Policies**: `failfast` returns EAGAIN immediately during recovery;
  `replay` re-forwards an idempotent read (SENDRECV only, never SEND)
  once after recovery within D.
- **Backend** (`src/backend-i2c/`): software-only I2C driver with 256
  simulated registers and a `0xFE` write counter for test observability.
- **bench-client** (`src/bench-client/`): paced traffic + per-call CSV
  latencies with a min/p50/p99/max summary.
- **faultforge.sh** (`scripts/`): `hang` (SIGSTOP), `kill` (SIGKILL),
  `status` for the backend in the guest.

## Design finding

`TimerTimeout` does not release a client blocked on a hung
resource-manager backend: the unblock waits for the hung server's
acknowledgement, so the timeout never fires (Day-1 S3: direct RM
timeout FAILED, `spikes/s3_timeout/exp-bisect.log`, `exp-send.log`,
`exp-unblock1.log`; raw-channel timeout works, `exp-raw.log`).
Killing the backend does unblock stuck senders (`exp-death.log`:
slay unblocks), so the product bounds every wait with a watchdog
that SIGKILLs a backend whose attempt exceeds A — the kill unblocks
forwards with ESRCH and the supervisor respawns.

## Measured bound (QEMU/TCG, not real hardware)

Per-test worst single call in the final M5 run (`m5-test.log`):

| Test | Worst call |
|------|-----------|
| T-03 (hang during traffic) | 105.5 ms |
| T-04 (kill during traffic) | 5.1 ms |
| T-05 (replay read across hang) | 146.9 ms |
| T-14 (8 concurrent clients, hung backend) | 113.2 ms |
| T-01 (100 Hz healthy reads) | 4.9 ms |
| T-06 (failfast probe during recovery) | 1.4 ms |
| T-07 (faulted write, never replayed) | 104.9 ms |

Every measured call returned within the total budget **D = 500 ms**;
worst observed overall is 238.0 ms (timeline-run replay: A + slow
recovery + one retry, QEMU/TCG). Test scripts assert against D+J
with J = 500 ms kept only as internal tolerance for TCG scheduling
variance; J is not part of the guarantee.
Across ten failfast fault runs (six demo runs: three Day-3, timeline,
verify, run 4; plus four recovery-shot runs) the worst call measured
105.9-135.5 ms with 3-7 EAGAIN errors per run, and across six demo
replay runs the worst call measured 144.4-238.0 ms with 0 errors
(`docs/day7-status.md` provenance table; TCG noise).

## Results in pictures

![Comparison card: without DriverTether the direct client stayed blocked 8.09-8.37 s; with failfast worst 105.9-135.5 ms; with replay worst 144.4-238.0 ms and 0 errors.](docs/img/comparison-card.svg)

*Same fault, three stories: a direct client stayed blocked for the full
8 s hold (8.09-8.37 s call across 7 runs); failfast bounded every call
(worst 105.9-135.5 ms, 3-7 EAGAIN errors); replay showed 0 errors
(worst 144.4-238.0 ms). Ranges across all committed fault runs (10
failfast: 6 demo + 4 recovery-shot; 6 replay; 7 blocked); see
`docs/day7-status.md`.*

![Failfast hang run: full latency trace plus fault zoom, 3 EAGAIN errors, worst 108.9 ms.](bench/plots/latency-failfast.png)

*Failfast hang run (this run: worst 108.9 ms, 3 errors; range across
10 runs 105.9-135.5 ms). Zoom: fault window ±300 ms, worst call annotated.*

![Replay hang run: full latency trace plus fault zoom, 0 errors, worst 144.4 ms.](bench/plots/latency-replay.png)

*Replay hang run (this run: worst 144.4 ms, 0 errors; range across
6 runs 144.4-238.0 ms). Same style as above; no fault-injection
timestamp is stored, so the window is defined as "first call > 20 ms".*

![Side-by-side failfast vs replay latency comparison.](bench/plots/compare-failfast-replay.png)

*Failfast vs replay side by side (same two runs as above).*

![Single-fault timeline from the incident log timestamp plus per-call CSV.](bench/plots/timeline-single-fault.png)

*Single-fault timeline: watchdog kill at incident t=24082236 ms,
HEALTHY 94 ms later (that recovery time is this run;
`bench/data/timeline-ff.log` — recovery ranges 40-126 ms across 16
committed incidents, see `docs/day7-status.md`). Only logged
timestamps are drawn.*

## What we measured and what we do NOT claim

| Topic | Measured | NOT claimed |
|-------|----------|-------------|
| `setsid()` in the I2C framework | child shows sid=1, pgrp=self; `waitpid` then reports exit while it runs | WHY it calls `setsid()` (closed source; cause not proven) |
| `TimerTimeout` vs RM backends | never fires on a hung RM (S3 `exp-send`/`exp-unblock1.log`); 60/60 on a raw channel (`exp-raw.log`) | that any timeout value would fix it; the product uses watchdog + SIGKILL instead |
| ESRCH death detection | dead backend unblocks stuck `devctl` with ESRCH; T-04 worst 9.5 ms | a heartbeat: a wedged-but-alive server is caught only by the watchdog (A) |
| `MsgReplyv` + `_RESMGR_NOREPLY` reply path | required shape; A1 byte-identical incl. `isend`/`isendrecv` | that it is the only possible shape; it is what this stack expects |
| Proxy overhead ~1.75 ms mean | 3×2000 interleaved: direct ~404 µs vs proxy ~2152 µs (`bench/B1.md`) | hardware numbers; an optimized path (per-call open dominates, not profiled finer) |
| No physical I2C bus | registers simulated in memory; hangs injected via SIGSTOP | real bus-fault behavior |
| QEMU/TCG timings | every number labeled; run-to-run variance documented | any claim about real-hardware timing |
| No separate DDK installed | `hw/i2c.h` + `libi2c-master.a` ship in SDP 8.0; no DDK tree here | "built with the DDK"; not a DDK-sample derivative |

## Error semantics

All client-visible errors are real `errno.h` constants
(`src/tether-i2c/main.c`, `TE_*` in `src/tether-i2c/tether.h`):

| Situation | Client sees | Notes |
|-----------|-------------|-------|
| Backend hung, call in flight (failfast) | `EAGAIN` (11) | Call was blocked in the per-call open; incident `ATTEMPT_TIMEOUT` |
| Backend died mid-`devctl` | `ETIMEDOUT` (260) | ESRCH from the forward; incident `BACKEND_DEATH` |
| Call arriving during recovery (failfast) | `EAGAIN` (11) | Retry; returns in ~ms |
| Replay: HEALTHY not back within D | `ETIMEDOUT` (260) | Not observed; every replay in testing succeeded |
| Stopping / slot table full | `EIO` (5) | Not observed in tests |
| Invalid lengths, pointers, slave address | `EINVAL` (22) | Never retried (T-11) |
| Unknown `devctl` command | `ENOTTY` (25) | Rejected by the resmgr framework default handler (T-11) |

Known quirk: a call blocked in `open()` when the kill lands reports
`EAGAIN` rather than `ETIMEDOUT`, while the incident log still records
`ATTEMPT_TIMEOUT`. `ESRCH` from a forward is internal only ("backend
gone") and never surfaces to clients.

## Exact environment

- QNX SDP 8.0 at `C:\Users\User\qnx800`; every QNX tool runs after
  `C:\Users\User\qnx800\qnxsdp-env.bat`. Compiler:
  `qcc -Vgcc_ntox86_64 -Wall -Wextra -std=gnu11` (clean, no warnings).
- Target VM `qnxvm` (`C:\Users\User\qnx-vm`, started by `start-qemu.bat`,
  TCG, SSH on 127.0.0.1:2222). If port 2222 answers, do not start a
  second VM.
- SSH: `ssh -p 2222 -i C:\Users\User\.ssh\id_ed25519 root@127.0.0.1`
  (add `-o StrictHostKeyChecking=no -o UserKnownHostsFile=NUL` for
  automation). No `mkqnximage --run/--getip`, no host->guest ping.
- No `make` on the Windows host: `scripts/make-all.bat` is the build
  driver (`all|deploy|test|clean`); the root `Makefile` delegates to it.

### Adapting paths

The paths above are the author's machine. Every script takes its
paths from environment variables (defaults = the values shown):

- `scripts/build.bat`: `QNX_SDP_ENV` (activation script),
  `QCC_TARGET` (`gcc_ntox86_64`), `QCC_FLAGS`
  (`-Wall -Wextra -std=gnu11`).
- `scripts/deploy.bat`: `QNXVM_SSH_HOST` (127.0.0.1),
  `QNXVM_SSH_PORT` (2222), `QNXVM_SSH_USER` (root),
  `QNXVM_SSH_KEY` (key path), `QNXVM_REMOTE_DIR` (/tmp),
  `QNXVM_SSH_OPTS` (StrictHostKeyChecking=no + NUL known-hosts).
- `scripts/make-all.bat`: `BUILD_DIR` (`build`), `ISEND_DIR`
  (SDK `target\qnx\x86_64\bin`), plus the `QNXVM_SSH_*` set above.
- `scripts/demo.bat`, `scripts/recovery-shot.bat`: `DT_SSH_KEY`
  (key path).
- `docs/codelab/codelab.bat`: `QNXSDP` (SDP root), `CL_SSH_HOST`,
  `CL_SSH_PORT`, `CL_SSH_USER`, `CL_SSH_KEY` (same defaults as the
  `QNXVM_SSH_*` set).

## Build, run, test

Prerequisites: the QNX SDP and VM above, the VM started (run
`C:\Users\User\qnx-vm\start-qemu.bat`, or reuse it if port 2222 already
answers), and an SSH key at `C:\Users\User\.ssh\id_ed25519` with guest
root access. All commands run from the repo root on the Windows host.

1. `scripts\make-all.bat all` — build everything into `build/`
   (warning-free `qcc` build).
2. `scripts\make-all.bat deploy` — build, then copy binaries and
   guest scripts to `/tmp` on the VM (slays old copies first).
3. `scripts\make-all.bat test` — deploy, then run the full guest
   suite (`tests/run_all.sh`). Takes about 30 minutes under TCG;
   ends with `RUN_ALL-PASS` or `RUN_ALL-FAIL`.
4. `scripts\demo.bat` — after deploy, run the ~2-minute video demo
   (`tests/demo.sh` on the guest): direct-client baseline, then the
   same fault under failfast and replay policies.

Manual run (guest paths after deploy):

```sh
/tmp/tether-i2c --public /dev/i2c0 --backend-u 1 \
    --backend-path /tmp/backend-i2c --attempt-ms 100 --deadline-ms 500 \
    --policy failfast --log /tmp/incidents.log --init "0x10=0xAA,0x11=0xBB" &
/tmp/bench-client /dev/i2c0 -n 1000 -r 100 -o /tmp/lat.csv
sh /tmp/faultforge.sh hang   # or: kill | status
```

`tether-i2c --help` documents every option. The proxy spawns and
supervises the backend itself; SIGTERM shuts both down cleanly.

## Tests

`tests/run_all.sh` runs, in order: `M2-SMOKE` (backend registers),
`A1` (direct-vs-proxy byte identity incl. `isend`/`isendrecv`), `T-03`
(hang during traffic), `T-04` (kill during traffic), `T-05` (replay
read), `T-06` (failfast immediacy), `T-07` (writes never replayed),
`T-01` (100 Hz reads + data identity), `T-11` (invalid input rejected),
`T-14` (8 concurrent clients, hung backend), `STABILITY` (50 hang/kill
cycles, leak check). Each prints `*-PASS`/`*-FAIL`. Results and measured
numbers: `docs/day2-status.md`.

## Test matrix

| Test | Proves | Result | Evidence |
|------|--------|--------|----------|
| M2-SMOKE | backend registers + counter semantics | PASS | `tests/test-m2-smoke.sh`, `docs/day2-status.md` |
| A1 | proxy byte-identical, incl. `isend`/`isendrecv` | PASS | `tests/test-a1.sh`, `docs/day2-status.md` |
| T-03 | hang: bounded calls + respawn + incident | PASS | `tests/test-t03.sh`, `docs/day2-status.md` |
| T-04 | kill: fast detection + recovery | PASS | `tests/test-t04.sh`, `docs/day2-status.md` |
| T-05 | replay read: 0 visible errors | PASS | `tests/test-t05.sh`, `docs/day2-status.md` |
| T-06 | failfast: immediate identifiable error | PASS | `tests/test-t06.sh`, `docs/day2-status.md` |
| T-07 | faulted write fails, never replayed | PASS | `tests/test-t07.sh`, `docs/day2-status.md` |
| T-01 | 100 Hz reads + direct/proxy identity | PASS | `tests/test-t01.sh`, `docs/day2-status.md` |
| T-11 | invalid input rejected, proxy survives | PASS | `tests/test-t11.sh`, `docs/day2-status.md` |
| T-14 | 8 concurrent clients on hung backend | PASS | `tests/test-t14.sh`, `docs/day2-status.md` |
| STABILITY | 50 hang/kill cycles, no leaks | PASS | `tests/test-stability.sh`, `docs/day2-status.md` |
| T8 | `tetherctl report` on a real log | PASS | `tests/test-t8.sh` (standalone), `docs/day3-status.md` |

Results from the Day-2 M5 run and the Day-3 clean-clone re-run
(`RUN_ALL-PASS` both); per-run numbers live in the status docs.

## Validation before building

Five spike experiments (S1-S5) ran on the real QNX 8.0 target before
any product code: I2C stub/client shape, pathname interposition,
timeout semantics, process lifecycle, thread-pool exhaustion
(`docs/day1-findings.md`, `spikes/`). Each product mechanism traces
to one: `_RESMGR_FLAG_BEFORE` shadowing to S2, watchdog + SIGKILL to
S3/S4, the fixed pool to S5. The spikes also recorded what failed
(direct RM timeout, `waitpid` tracking); the product routes around
both.

## I2C sources used (honest category fit)

No separate DDK package is installed on this machine. The backend is an
`i2c_master_getfuncs` module built from `hw/i2c.h` plus the
`libi2c-master.a` driver library shipped with SDP 8.0:

- header: `C:\Users\User\qnx800\target\qnx\usr\include\hw\i2c.h`
- library: `C:\Users\User\qnx800\target\qnx\x86_64\lib\libi2c-master.a`
  (linked with `-li2c-master -lsecpol`)
- reference: `DCMD_I2C_SEND` / `DCMD_I2C_SENDRECV` and
  `i2c_send_t` (16 B) / `i2c_sendrecv_t` (20 B) from that header; the
  framework registers `/dev/i2c%d` and accepts only `--u N` / `--b N`
  (verified against the Day-1 spike transcripts).

QNX does publish an "Inter-integrated circuit (I2C) DDK" section whose
library-reference page defers to the BSP guide's I2C chapter for "the I2C
framework", and that chapter names `libi2c-master` as the provided
single-threaded resource-manager framework library (local install:
`.../com.qnx.doc.neutrino.custom_bsp/topic/i2c/
i2c_framework_Resmgr_design.html`) and `<hw/i2c.h>` as its public header
("defines the hardware and application interfaces"). But no statement
found identifies these artifacts as part of "the DDK" as a deliverable,
and no separate DDK package is installed here — so this project does not
claim to be "built with the DDK".

## QNX evidence (for reviewers)

QNX-specific APIs and where they are used:

- `resmgr_attach` with `_RESMGR_FLAG_BEFORE`: `src/tether-i2c/main.c`
  (public node shadows the backend; proven in `spikes/s2_rm`).
- Dispatch + fixed thread pool (`thread_pool_*`): `src/tether-i2c/main.c`
  (pool 8, low = high = max; `spikes/s5_pool`).
- `MsgReplyv` + `_RESMGR_NOREPLY` reply path: `reply_i2c` in
  `src/tether-i2c/main.c` (A1 diagnosis).
- Process spawn/kill/respawn as root (`posix_spawn`, `slay`, SIGKILL):
  `src/tether-i2c/sup.c`, `src/tether-i2c/watch.c`,
  `scripts/faultforge.sh` (`spikes/s4_proclife`).
- I2C driver library (`hw/i2c.h`, `i2c_master_getfuncs`, `I2C_ADD_FUNC`,
  `-li2c-master -lsecpol`): `src/backend-i2c/backend-i2c.c`,
  `src/bench-client/bench-client.c` (`spikes/s1_i2c`).
- `ClockCycles()` + `SYSPAGE_ENTRY(qtime)->cycles_per_sec` timing:
  `bench/b1cycles.c`, `bench/clockres.c` (see `bench/B1.md`).

Proof it runs on QNX 8.0: the guest reports `QNX qnxvm 8.0.0
... x86pc x86_64` (`uname -a`, verified this session), `pidin`-based
process checks run in T-03/T-04/T-05/T-14/STABILITY, and the stock QNX
`isend`/`isendrecv` utilities run through the proxy in A1/T-01.

The attach call ([`src/tether-i2c/main.c:346-347`](https://github.com/EddyDeOleo/driver-tether/blob/07e4e674367027c66eb44f1f8b755c8fe89d1324/src/tether-i2c/main.c#L346-L347)):

```c
id = resmgr_attach(dpp, &rattr, g_cfg.public_path, _FTYPE_ANY,
                   _RESMGR_FLAG_BEFORE, &connect_funcs, &io_funcs, &attr);
```

Recovery renumbers the backend PID (demo log, via `tests/pidof.sh`
over `pidin -p`; regenerate with `scripts\demo.bat`):

```
proxy pid=73871385 backend pid=73879579
backend pid now=73990172 (respawned)
```

## Next steps

Replacing the simulated registers with a real I2C driver on hardware
(for example a Raspberry Pi 5) is future work.

## Limitations

- T-06 is timing-sensitive under TCG noise: it failed once on a noisy
  host run with the correct rc=11 but 118 ms vs the < 50 ms gate,
  passed on standalone re-run at 0.47 ms and in the confirmation full
  run (`docs/day4-status.md`). We report it instead of hiding it.

- No physical I2C bus: the backend simulates registers in memory, and
  hangs are injected with SIGSTOP, not real bus faults.
- All timings are QEMU/TCG (emulated, noisy), not real-hardware numbers.
- `clock_getres(CLOCK_MONOTONIC)` reports 1 ms, but consecutive
  `clock_gettime` deltas were all nonzero (436 ns floor), so sub-ms
  percentiles are meaningful here; see `bench/B1.md`.
- `TimerTimeout` is not used against the resource-manager backend: Day 1
  proved the unblock pends on the hung server's ack, so a timeout never
  fires. The bound is enforced by the watchdog + SIGKILL design instead
  (kill unblocks stuck forwards with ESRCH; supervisor respawns).
- No `waitpid` supervision: the backend was measured calling `setsid()`
  at startup (child shows sid=1, pgrp=own-pid), after which `waitpid`
  on its pid reports exit while it keeps running. Death is observed
  through ESRCH / failed opens instead. (Measured behavior only; the
  framework is closed-source, so no deeper cause is claimed.)
- Pure-`SEND` length quirk: a 64-byte `DCMD_I2C_SEND` through the
  direct backend path wrote only the first byte(s), while the same
  length inside SENDRECV works. Direct-path too, so the proxy is
  transparent to it; no test needs large SENDs.
- A call blocked in `open()` when the kill lands reports `EAGAIN`
  rather than `ETIMEDOUT`, while the incident log still records
  `ATTEMPT_TIMEOUT` (see Error semantics).
- Recovery stalls (not client calls) if the backend wedges during the
  respawn path-wait itself: client calls still fail fast within D, but
  HEALTHY waits for the path. No heartbeat side-channel (out of scope).
- Treating `DCMD_I2C_SENDRECV` as an idempotent read is a POLICY
  ASSUMPTION: devices whose reads change state (clear-on-read
  registers, FIFO pops) must not be replayed. A per-address
  allowlist is future work (not implemented).
- The proxy itself is a single point of failure: nothing supervises
  `tether-i2c` in this MVP. If the proxy dies, clients see the raw
  errors until it is restarted by hand.
- Out of scope: STALE_OK/DEGRADED, hot reconfiguration, priority
  inheritance, SPI/CAN/UART. (Latency plots exist: `bench/`. Minimal
  `tetherctl report <logfile>` pretty-prints the incident log.)

Note: the QNX SDP 8.0 used here runs under the QNX Everywhere
non-commercial license; this project itself is MIT (`LICENSE.txt`).
