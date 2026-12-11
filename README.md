# DriverTether

A supervisor for QNX I2C drivers. A proxy resource manager owns the public
device name and forwards transactions to a backend driver. In every
measured run, each client call returned within the total budget
**D = 500 ms** (worst observed 146.9 ms, QEMU/TCG) even when the backend
hangs or dies; the backend is recovered without a reboot, and incidents
are logged.

Built for the QNX Global Hackathon 2026. Day 1 validated the risky
assumptions with throwaway spikes (kept under `spikes/`); Day 2 built this
core. See `docs/day1-findings.md` and `docs/day2-status.md`.

Why QNX: drivers here are ordinary user-space processes, so a supervisor
can hold a hung driver to a deadline by killing and respawning it without
a reboot; the proxy takes over the public device name through pathname
interposition (`resmgr_attach` with `_RESMGR_FLAG_BEFORE`); and client
calls are message passing, which gives the clean failure semantics the
proxy relies on (a dead server unblocks senders with ESRCH). Similar
supervision could be built elsewhere with enough plumbing; on QNX these
are the native primitives, so the design is small.

## How it works

```
                        +---------------- tether-i2c ------------------+
                        | public /dev/i2c0 (_RESMGR_FLAG_BEFORE)      |
clients --devctl-->     | fixed pool(8): validate -> open be -> fwd   |
  (bench-client,        | watchdog thread: attempt > A -> SIGKILL be   |
   isend/isendrecv)     | supervisor: respawn -> path wait -> --init  |
                        | incident ring(256) -> --log                 |
                        +------------------+--------------------------+
                                           | per-call devctl to private path
                                           v
                                     /dev/i2c1 (backend-i2c,
                                      i2c_master_getfuncs module,
                                      256 simulated registers)

faults in from scripts/faultforge.sh (slay -h/-9); SIGTERM stops both.
```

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
worst observed overall is 146.9 ms (T-05: A + recovery + one retry).
Test scripts assert against D+J with J = 500 ms kept only as internal
tolerance for TCG scheduling variance; J is not part of the guarantee.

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
4. `scripts\demo.bat` — after deploy, run the 90-second video demo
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

## Limitations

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
- Out of scope: STALE_OK/DEGRADED, hot reconfiguration, priority
  inheritance, SPI/CAN/UART. (Latency plots exist: `bench/`. Minimal
  `tetherctl report <logfile>` pretty-prints the incident log.)

Note: the QNX SDP 8.0 used here runs under the QNX Everywhere
non-commercial license; this project itself is MIT (`LICENSE.txt`).
