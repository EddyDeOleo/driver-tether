# Day-2 status

Core implementation milestones M1-M5 plus this report (M6). All timings
QEMU/TCG, not real hardware. Suite: `scripts\make-all.bat test`
(builds, deploys, runs `tests/run_all.sh` on the guest).

## Test table

| T-id | Result | Evidence |
|------|--------|----------|
| M2-SMOKE | PASS | `m5-test.log` (also `m2-test.log`): regs read back AA BB, 0xFE counter == 1, addr-phase uncounted |
| A1 | PASS | `m5-test.log` (also `m1-test.log`): `a1_client` direct-vs-proxy diff clean (rc/info/rx), `isend`/`isendrecv` identical both paths |
| T-03 (hang) | PASS | `m5-test.log`: 1500 calls, 3 errors, max 105.5 ms, ATTEMPT_TIMEOUT recovery=41 ms, pid changed, init AA BB back |
| T-04 (kill) | PASS | `m5-test.log`: 1500 calls, 4 errors, max 5.1 ms, BACKEND_DEATH recovery=41 ms, pid changed, init AA BB back |
| T-05 (replay read) | PASS | `m5-test.log`: 1500 calls, errors=0 with a mid-run hang, max 146.9 ms, ATTEMPT_TIMEOUT, pid changed, data AA BB |
| T-06 (failfast) | PASS | `m5-test.log`: probe during stalled recovery: rc=11 in 1.4 ms (far below A=100 ms) |
| T-07 (no write replay) | PASS | `m5-test.log`: faulted write failed in 104.9 ms, counter delta=0, reg 0x20 != 0x57 afterwards |
| T-01 (100 Hz reads) | PASS | `m5-test.log`: 1000 reads at 100 Hz, errors=0, max 4.9 ms; isendrecv direct-vs-proxy identical; counter == 3 (init only) |
| T-11 (invalid input) | PASS | `m5-test.log`: 10/10 malformed devctls rejected (9x rc=22, 1x rc=25), proxy alive + serving, 0 incidents |
| T-14 (8x concurrent hung) | PASS | `m5-test.log` (standalone re-run after test-script fix): all 8 clients within budget (max 100.8-113.2 ms, 3-4 errors each), ATTEMPT_TIMEOUT recovery=47 ms, post-run max 3.4 ms errors=0 |
| STABILITY (50 cycles) | PASS | `m5-test.log` (standalone re-run): backend/proxy/fd counts unchanged (1/11-lines/7), tail bench 0 errors, serving at end |

## Measured numbers (QEMU/TCG, final M5 run)

- Healthy `devctl` round trip through proxy: p50 ~1.9 ms, p99 ~4 ms
  (per-call backend open dominates; fine against D=500 ms).
- Hang during traffic (A=100 ms): worst call 105.5 ms (watchdog kill +
  unblock), recovery 41 ms, 3 failed calls per 1500 (all EAGAIN).
- Kill during traffic: worst call 5.1 ms (ESRCH, no wait for A),
  recovery 41 ms, 4 failed calls (first ETIMEDOUT, then EAGAIN gap).
- Replay read across a hang: 0 visible errors, worst 146.9 ms
  (A + recovery + retry).
- Failfast probe during recovery: EAGAIN in 1.4 ms.
- 8 concurrent clients, hung backend: every client within budget
  (worst 100.8-113.2 ms), 3-4 errors each, recovery 47 ms; post-run
  max 3.4 ms with 0 errors (pool not exhausted).
- 50 hang/kill cycles: backend/proxy/fd counts unchanged, 0 tail errors.
- `clock_getres(CLOCK_MONOTONIC)` = 1 ms (reported by bench-client).
- Budget: worst observed call 146.9 ms against D = 500 ms (3.4x margin).
  Test scripts assert against D+J (J = 500 ms) as internal tolerance
  for TCG scheduling variance.

## How the bound holds (D = 500 ms)

Every measured call returned within D; worst observed 146.9 ms
(T-05, replay across a hang). Per-test worst case (final M5 run):

| Test | Worst call |
|------|-----------|
| T-03 (hang) | 105.5 ms |
| T-04 (kill) | 5.1 ms |
| T-05 (replay) | 146.9 ms |
| T-14 (8x concurrent, hung) | 113.2 ms |
| T-01 (healthy) | 4.9 ms |
| T-06 (failfast probe) | 1.4 ms |
| T-07 (faulted write) | 104.9 ms |

- Healthy: ~ms. Hung attempt: A + kill/unblock (~106 ms measured).
  Death mid-call: ESRCH in ms. Calls during recovery: failfast in ms
  (failfast) or wait + one retry within D (replay).
- Analytical note: a second fault landing during a replay could
  stretch one call toward ~D + A; this was not observed (every fault
  injected in testing was single). A recovery that itself stalls
  (wedged backend during respawn path-wait, known limitation) never
  blocks client calls: they fail fast until HEALTHY returns.
- J = 500 ms survives only as an internal test tolerance (scripts
  assert against D+J) for TCG scheduling variance; it is not part
  of the product guarantee.

## Deviations from the Day-2 prompt

1. **No waitpid supervision.** The libi2c-master framework calls
   `setsid()` at startup (measured: child shows sid=1 pgrp=own-pid
   while a normally spawned peer keeps its birth session). After that,
   `waitpid(specific-pid)` returns the pid with status 0 immediately
   while the backend runs fine (reproduced with a minimal spawner).
   Death is therefore observed through ESRCH / failed opens, and
   recovery is trigger-driven (watchdog kill or witness thread) rather
   than waitpid-driven. Mid-traffic death detection is still far below
   A (7 ms measured). A best-effort `waitpid(-1, WNOHANG)` sweep drains
   zombies after each recovery.
2. **Proxy reply via raw MsgReplyv, not _RESMGR_PTR.** The resmgr
   framework consumes `iov[0]` of a devctl reply, so the mimicked
   framework shape `[16B header (0,N,N,0)][data]` must bypass it with
   `MsgReplyv` + `_RESMGR_NOREPLY` (both SDK-verified). Without this,
   `isendrecv` prints nothing (A1 diagnosis; see `reply_i2c`).
3. **Day-1 finding refined.** "Devctl data replies need a 16B header"
   holds only when the reply exceeds the request nbytes; the I2C
   framework's replies stay within it and arrive headerless-parseable
   with `dev_info_ptr` = recv_len/len.
4. **bench-client built in M3**, not M5: T-03/T-04 need scripted
   traffic + latency stats, so the specified tool was built when its
   first consumer needed it.
5. **T-03/T-04/T-05/T-07 use faultforge.sh**; T-06 uses raw `slay`
   (needs `-u` release and a tight hold loop, outside faultforge's
   specified hang/kill/status surface).

## Open bugs and quirks

1. **Framework pure-SEND length quirk (not a proxy bug).** A 64-byte
   `DCMD_I2C_SEND` through the direct backend path wrote only the
   first byte(s) (observed via register reads), while the same length
   inside SENDRECV works and small SENDs work. Affects direct access
   too, so the proxy is transparent to it; no test needs large SENDs
   (writes here are 2 bytes). Not investigated further (closed-source
   framework).
2. **Recovery stalls if the backend wedges during the respawn
   path-wait/open itself.** Client calls still fail fast (bound holds);
   only HEALTHY is delayed. Would need open-with-timeout or a second
   watchdog to fix.
3. **Hung calls blocked in open() report EAGAIN, not ETIMEDOUT**
   (the open fails after the kill lands during RECOVERING). Both are
   documented, bounded, and replayable; the incident still logs
   ATTEMPT_TIMEOUT. Could refine to age-aware errors later.
4. `slay -STOP` is not valid syntax; hold is `slay -h` (verified via
   `use slay`). `ls` of any path served by a stopped server hangs,
   even without `-l` (refines the Day-1 "plain ls is safe" rule: only
   directory listings without touching the node are safe).
5. Manual `deploy.bat` calls must slay+rm the guest binary first
   (text-busy fails the scp); `make-all deploy` already does this.
   Stale-binary runs (deploy racing a dying process) cost one
   debugging round; always check for new log markers after deploy.
6. Resolved test-script bug (no product impact): the first T-14
   revision ended its traffic phase with a bare `wait`, which also
   waits for the never-exiting background proxy, so the suite hung
   after T-11. Fixed in `1ab0d61` (wait only for the bench pids);
   T-14 and STABILITY were re-run standalone with host-side timeouts
   and both PASS. Lesson: never a bare `wait` next to a background
   server in guest scripts.

## Milestones and commits

- M1 (forwarding proxy + A1): `8a58c2b`
- M2 (production backend-i2c): `2b57d49`
- M3 (watchdog + supervisor; T-03, T-04): `8e9b999`
- M4 (policies; T-05, T-06, T-07): `f28b7ff`
- M5 (faultforge, T-01, T-11, T-14, stability): `daa5b2a` + `1ab0d61`
  (T-14 wait fix; T-14/STABILITY re-run standalone)
- M6 (this report + README): this commit
