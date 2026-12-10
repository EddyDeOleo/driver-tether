# Day-1 findings — DriverTether technical spike (2026-12-10)

Target: QNX 8.0.0 x86_64 under QEMU/TCG (`qnxvm`). Toolchain: QNX SDP 8.0,
`qcc -Vgcc_ntox86_64` (GCC 12.2.0), `-Wall -Wextra -std=gnu11` everywhere
unless noted. **Every timing below is labeled QEMU/TCG, not real hardware.**
Spike code is throwaway-quality; kept under `spikes/` as evidence.

## 1. Verification table V-1..V-9

| ID | Topic | Status | Evidence (file) | API / header names found |
|---|---|---|---|---|
| V-1 | Names/precedence: proxy can own public name | VERIFIED | `spikes/s2_rm/exp-{a,b,c}.log` | `resmgr_attach` (`sys/dispatch.h:100`), `_RESMGR_FLAG_BEFORE/AFTER` (`sys/resmgr.h:222-223`); last-wins default; BEFORE wins in every order; duplicate attach allowed |
| V-2 | Timeout semantics: bound waits on hung server | PARTIAL | `spikes/s3_timeout/exp-raw.log` (works raw), `exp-bisect/-send/-unblock1.log` (hangs, truncated), `exp-death.log` (slay unblocks) | `TimerTimeout` (`sys/neutrino.h:908`), `_NTO_TIMEOUT_SEND/REPLY` (`:122-123`), `SIGEV_UNBLOCK` (`sys/siginfo.h:69`), `_NTO_CHF_UNBLOCK` (`sys/neutrino.h:515`); direct RM timeout FAILED (unblock-ack pends), supervisor-slay fallback VERIFIED |
| V-3 | I2C devctl structs/headers | VERIFIED | `spikes/s1_i2c/client-run.log` (LOOPBACK OK), header quotes in `spikes/s1_i2c/README.md` §6 | `hw/i2c.h`: `DCMD_I2C_SEND/SENDRECV/...`, `i2c_send_t` (16B), `i2c_sendrecv_t` (20B), `i2c_master_funcs_t`, `I2C_ADD_FUNC`; client layouts confirmed empirically |
| V-4 | Stub sample structure/options | VERIFIED | `spikes/s1_i2c/transactions.log`, `options-confirm.log`, `libi2c-master-nm.txt` | No DDK/sample sources exist (verified absent); SDK ships `libi2c-master.a` (`T main`, needs `U i2c_master_getfuncs`) + `isend/isendrecv`; driver registers `/dev/i2c%d`; options `--u N`, `--b N` only (disasm + probes) |
| V-5 | Priority inheritance | UNVERIFIED | — | Not tested this session (no claim made) |
| V-6 | `CLOCK_MONOTONIC` resolution | VERIFIED | `spikes/s3_timeout/exp-raw.log:2` | `clock_getres` = 1ms (QEMU/TCG) |
| V-7 | Privileges / SIGKILL on stopped process | VERIFIED | `spikes/s4_proclife/exp-s4.log` | uid=euid=0; `posix_spawn` (`spawn.h:69`), `waitpid/WNOHANG` (`sys/wait.h:104,53`), `SIGKILL/SIGSTOP` (`signal.h:100,116`); stopped child killable+reapable (4.0ms) |
| V-8 | Thread pool API | VERIFIED | `spikes/s5_pool/exp-s5.log` | `thread_pool_attr_t/create/start` (`sys/dispatch.h:230-258`), `resmgr_unblock` (`:106`); pool (lo2/hi3/max4) exhausts: PING 0.7ms → 50.1s |
| V-9 | `qcc -std` behavior | VERIFIED | `spikes/s0_env/build(-c11).log`, all `build*.log` | `-std=gnu11`: clean everywhere incl. resmgr/posix/spawn/pthread; strict `-std=c11`: clean for hello (no POSIX decls needed); toolchain GCC 12.2.0 (host tool names) |

## 2. Measured numbers (all QEMU/TCG)

- S3 raw timeouts (n=60, D=200ms): 60/60 `ETIMEDOUT(260)`; `(elapsed-D)`:
  min=0.94ms, p50=2.06ms, p99=3.30ms, max=3.30ms.
- S3 server-thread→raw-channel (T1, n=3+3): `ETIMEDOUT` @ 259-302ms
  elapsed (~60-100ms over D — TCG roundtrip overhead on tiny samples).
- S3 RM forward / SEND-state / `pthread_cancel`: NO return (hung minutes;
  logs truncated at hang point); backend death unblocks with `ESRCH`
  (~instant; next forward fails in 0.9ms).
- S4: SIGKILL→reaped 11.8ms (waiter) / 15.1ms (join); WNOHANG-on-stopped=0;
  SIGKILL-on-stopped→reaped 4.0ms; status `SIGNALED(9)`; respawn×100
  per-cycle min=26.1ms, p50=34.7ms, max=65.4ms; procs 116→116, leftovers 0.
- S5: idle PING 0.7ms; saturated PING 50.1s; 6 HANGs completed
  10.0/10.0/20.0/30.0/40.1/50.1s (pool never observably reached max=4).
- S1: `isend`/`isendrecv` loopback bytes exact; `sizeof` 16/20.

## 3. Surprises and blockers

### Surprises (behavioral)
1. **No DDK installed — and not needed.** No `*ddk*`/`src`/`*sample*`
   anywhere; no `i2c-*` driver binaries; but `hw/i2c.h` +
   `libi2c-master.a` + `isend/isendrecv` suffice to build/run a
   software-only I2C driver in the VM (S1 GO).
2. **The I2C framework's CLI is `--u N`/`--b N` only** (found via
   disassembly of `options.o`, confirmed on guest); all single-dash args
   silently ignored; `--bogus` silently parsed as `--b`+garbage.
3. **Duplicate `resmgr_attach` on a taken path SUCCEEDS** and takes over
   (last-wins) — the enabling fact for Plan A (S2).
4. **devctl data replies need a 16-byte `struct _io_devctl_reply` header**
   prepended (payload alone → client gets rc=0 + zeroed buffer). Copied
   from `libi2c-master.a`, verified (S2).
5. **Custom `read()` payload replies never arrived** (client EOF despite
   server `MsgReply` rc=0 to a live rcvid) — root cause NOT chased;
   devctl unblocked the spike. Open puzzle (S2).
6. **TimerTimeout does NOT bound RM forwards** (S3 headline): RM dispatch
   channels behave as `_NTO_CHF_UNBLOCK` — timer-unblock AND
   `pthread_cancel` pend on server ACK; a wedged server hangs the waiter
   forever (SEND and REPLY states, libc and raw sends). Isolated to the
   flag on a raw channel (0→fires, UNBLOCK→hangs).
7. **Server death unblocks everything** (`ESRCH`, fast) — the validated
   fallback: supervisor slays hung backend (S3+S4).
8. **`_IO_CLOSE` (0x116) ghost message** on client death without detach;
   clean `ConnectDetach` is silent; connect-after-death → `ESRCH`.
9. **`thread_pool_start()` RETURNS** (non-blocking); main must linger.
   Pool never observably grew to maximum=4 under sustained overload (S5).
10. `posix_spawn` costs ~35ms p50 under TCG (fine for rare restarts).
11. `devctl()` returns errno as its VALUE (stale libc `errno` misled us
    once); `TimerTimeout` re-arm rc=80-when-pending is benign.

### Workflow surprises (host/guest tooling)
12. Long one-liner ssh commands (~1100+ chars) silently produced nothing
    (3×); guest `.sh` scripts via scp are reliable — all multi-step
    experiments use them.
13. `scp` onto a RUNNING guest binary fails (`dest open: Failure`);
    slay+rm first.
14. Guest background processes must be fully redirected or ssh hangs.
15. Terminating a hung host session also wipes its guest foreground
    processes; backgrounded+redirected ones survive clean ssh exits (but a
    30-min-stuck REPLY pair proved hangs are otherwise stable).
16. Watchdog `(sleep N; slay …)` subshells twice failed to slay (cause
    UNVERIFIED); interactive slays always worked. Detached-background +
    peek is the reliable hang-risky pattern.
17. `ls -l`/`stat` on a wedged-RM path HANGS (stat queues); plain `ls`
    and `pidin` are safe.
18. Our own `.gitignore` prefix patterns (`s3_*`) swallowed S3 sources
    once, and S5 binaries were committed once — both fixed (explicit
    binary list; sources pushed).

### Blockers
- **NONE blocking.** S1 (no DDK) looked like THE blocker but dissolved:
  the SDK framework is sufficient. S3 direct timeout failed but the
  supervisor-slay fallback is proven (brief explicitly allows GO).

## 4. GO / NO-GO

**GO.** S1 works (stub built/run, no DDK needed). S3 works via the
validated fallback (supervisor slays hung backend → proxy unblocks with
`ESRCH` → respawn; brief: fallback-GO still counts). S4 works
(spawn/stop/kill/reap, leak-free). S2 landed Plan A (proxy owns the
public name with `_RESMGR_FLAG_BEFORE`, order-independent, clean
failback on proxy death).

### Recommended next step (exact)
Design-then-build the product around the validated architecture (details
for the SRS author):
- Backend: real I2C driver = `i2c_master_getfuncs` module + `-li2c-master
  -lsecpol` on a PRIVATE `/dev/i2cN` (`--u N`); public name owned by proxy.
- Proxy RM on the public name with `_RESMGR_FLAG_BEFORE`; forwards
  synchronously (worker pool optional — it does NOT bound wedge time).
- Supervisor process (S4 pattern): heartbeat side-channel from proxy over
  a plain `ChannelCreate(0)` channel (raw channels always answer, S3-T1);
  stale heartbeat → `slay -9` backend (proxy unblocks `ESRCH`, S3-death)
  → `posix_spawn` respawn (~35ms under TCG); clients see a clean error
  for in-flight calls and succeed on retry.
- Then implement `tether-i2c` (backend module), proxy, `tetherctl`,
  in that dependency order, reusing the spike oracles as tests.

## Appendix: environment, git, license (Day-1 record)

- License: `LICENSE.txt` = MIT (Eddy Yail De Oleo Arias, 2026). Kept as-is
  per brief (acceptable name; no rename without confirmation).
- Git: nested repo at `C:/Users/User/driver-tether` (parent `C:/Users/User`
  holds an unrelated empty repo with remote `.../User.git` — untouched).
  Branch `main`, remote `origin=https://github.com/EddyDeOleo/driver-tether`.
  Identity: existing GLOBAL `user.name=Eddy Yail De Oleo Arias`,
  `user.email=20242152@itla.edu.do` (no local override needed). All spikes
  pushed to `origin/main` (small commits per spike).
- Scripts: `scripts/build.bat` (`qcc -Vgcc_ntox86_64 -Wall -Wextra
  -std=gnu11` + env-overridable `QNX_SDP_ENV/QCC_TARGET/QCC_FLAGS`),
  `scripts/deploy.bat` (scp + optional `run`; env-overridable
  `QNXVM_SSH_*`). First commit: `cea4ffe`.
- Guest baseline (S0): `QNX qnxvm 8.0.0 2026/10/30-09:10:05EDT x86pc x86_64`;
  `pidin info` OK; no `/dev/i2c*`, no `isend/isendrecv`, no `/sbin` in image.
- Guest left clean: all spike processes slain, no `/dev/spike/*` or
  `/dev/i2c*` registrations (verified post-run; `/tmp` binaries remain —
  harmless, overwritten next session).
- VM left RUNNING (`qemu-system-x86_64` via `start-qemu.bat`, SSH
  127.0.0.1:2222). If it is down later, rerun `start-qemu.bat` (allow
  ~3 min under TCG; our boots answered in ~10s).
- Per-spike READMEs under `spikes/sN_*/` hold full transcripts, header
  line refs, and repro commands. V-5 (priority inheritance) is the only
  item left UNVERIFIED by design.
