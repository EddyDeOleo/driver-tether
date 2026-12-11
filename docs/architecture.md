# DriverTether architecture (as built, Day 2)

## Components

```
clients --> /dev/i2c0 (tether-i2c proxy) --> /dev/i2c1 (backend-i2c)
                     |
                     +-- spawns / kills / respawns the backend, keeps the
                         incident log, replays --init after each respawn
```

- `src/tether-i2c/`: proxy resource manager + supervisor in one
  process (`main.c` attach/dispatch/devctl/reply, `fwd.c` validation
  + forward, `sup.c` supervisor/recovery/incidents, `watch.c`
  in-flight table + watchdog, `tether.h` shared definitions).
- `src/backend-i2c/`: software-only I2C driver: an
  `i2c_master_getfuncs` module (Day-1 pattern) with 256 simulated
  registers and a `0xFE` write counter for test observability.
- `src/bench-client/`: traffic oracle (paced reads/writes, per-call
  CSV, SUMMARY line). `scripts/faultforge.sh`: `hang`/`kill`/`status`
  via verified `slay` syntax.

## Message flow (one read)

1. Client `devctl(DCMD_I2C_SENDRECV)` on `/dev/i2c0` reaches the
   proxy: it owns the public name with `_RESMGR_FLAG_BEFORE`, shadowing
   anything else on that prefix (proven in `spikes/s2_rm`).
2. A fixed-pool thread (`TETHER_POOL_SIZE` 8, low = high = max)
   validates lengths/pointers/slave address (`fwd.c`; `i2c_send_t`
   16 B, `i2c_sendrecv_t` 20 B), acquires an in-flight slot pinned to
   the current backend generation, and opens the backend path
   **per call** (`attempt_open` in `main.c`: no shared fd, so a
   respawn can never invalidate us).
3. The request buffer is forwarded in place with `devctl` on the
   backend fd; rx bytes land at `data+20`. The proxy replies with raw
   `MsgReplyv` (`[16B header (0,N,N,0)][data]`, `_RESMGR_NOREPLY`),
   mimicking the libi2c-master reply shape the libc client path
   expects (A1 diagnosis; the resmgr framework would otherwise consume
   `iov[0]`).

## Detection and recovery

- **Hang**: the watchdog thread (`watch.c`) sleeps on a
  `CLOCK_MONOTONIC` condvar until the earliest attempt deadline. An
  attempt older than **A** (default 100 ms) against the current
  backend generation flips the state to RECOVERING and SIGKILLs the
  backend; the kill unblocks stuck forwards with ESRCH (Day-1 S3
  result). Generation pinning keeps an old slot from ever killing a
  fresh backend.
- **Death**: observed through ESRCH from a forward or a failed
  backend open (`sup_note_backend_gone`), far below A. There is no
  `waitpid` supervision: the backend was measured calling `setsid()`
  at startup, after which `waitpid` on its pid reports exit while it
  keeps running; a best-effort `waitpid(-1, WNOHANG)` sweep drains
  zombies after each recovery.
- **Recovery** (`sup.c`): SIGKILL if alive, respawn via the verified
  spawn mechanism, bounded wait for the private path, replay the
  `--init` addr=val list, state back to HEALTHY. One incident entry
  per episode (type, op, A/D in force, detection->HEALTHY duration,
  outcome) in a 256-entry ring, flushed to `--log` per incident.
- **States**: STARTING -> HEALTHY -> RECOVERING -> HEALTHY
  (+ STOPPING). The state mutex is never held across a forward.

## Policies (calls that fail because of recovery)

- `failfast`: return `EAGAIN` (RECOVERING) / `ETIMEDOUT` (attempt)
  immediately; see the Error semantics table in `README.md`.
- `replay`: an idempotent read (SENDRECV only; SEND writes are never
  replayed) that fails with `ETIMEDOUT`/`EAGAIN` waits for HEALTHY
  within the total budget **D** (default 500 ms) and is re-forwarded
  exactly once. Full errno mapping in `README.md`; numbers in
  `docs/day2-status.md`.

## Why this shape (Day-1 verdicts, kept)

- `TimerTimeout` does not bound a forward blocked on a hung
  resource-manager backend (the unblock pends on the server's ack),
  so the bound is enforced by kill + respawn, not by arming timeouts.
- Thread pool is fixed-size: a wedged backend would otherwise exhaust
  a growing pool (spikes/s5_pool); the watchdog bounds each forward.
- No heartbeat side-channel (out of scope): the per-attempt watchdog
  also catches a backend wedged inside its resource manager, which a
  heartbeat on a separate channel would miss.
