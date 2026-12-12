# DriverTether architecture (as built, Day 2)

## Diagrams (product only; no spikes, no tests)

### a. Components

```mermaid
flowchart TB
    subgraph CL["Clients (any devctl app)"]
        BC["bench-client\npaced traffic + CSV"]
        IS["isend / isendrecv\nstock QNX utils"]
    end
    subgraph PX["tether-i2c on /dev/i2c0 (public node)"]
        POOL["fixed thread pool x8"]
        FWD["validation + forwarding"]
        SLOT["in-flight table + watchdog"]
        SUP["supervisor\nspawn / respawn / init"]
        INC["incident ring (256)\n+ --log file"]
    end
    subgraph BE["backend-i2c on /dev/i2c1 (private node)"]
        LIB["libi2c-master resmgr"]
        REG["256 simulated registers"]
    end
    FF["faultforge.sh\nexternal signal injector"]
    TC["tetherctl\noffline log reader"]
    BC -->|"devctl()"| POOL
    IS -->|"devctl()"| POOL
    POOL --> FWD
    FWD -->|"devctl() per call"| LIB
    FWD -.-> SLOT
    SLOT -->|"SIGKILL, attempt older than A"| BE
    SUP -->|"posix_spawn / respawn"| BE
    SUP --> INC
    FF -.->|"slay -h / -9"| BE
    INC -.->|"reads file only, never controls"| TC
```

Sources: `src/tether-i2c/{main,fwd,sup,watch}.c`, `src/backend-i2c/`,
`src/bench-client/`, `scripts/faultforge.sh`, `src/tetherctl/`.
`tetherctl` only pretty-prints the incident log file; it sends nothing
to the proxy. `faultforge.sh` only signals the backend process.

### b. One hang recovery (sequence, with measured numbers)

```mermaid
sequenceDiagram
    participant C as client (bench-client)
    participant P as proxy pool thread
    participant W as watchdog
    participant S as supervisor
    participant B as backend
    C->>P: devctl SENDRECV (slot, t0)
    P->>B: open + devctl per call (blocks: held)
    Note over P,B: attempt age passes A = 100 ms
    W->>W: slot older than A, same generation
    W->>B: SIGKILL
    B-->>P: stuck forward unblocks with ESRCH
    S->>B: respawn (posix_spawn)
    S->>S: wait private path + --init replay
    S->>P: HEALTHY, incident logged (recovery 40-126 ms)
    alt failfast
        P-->>C: EAGAIN / ETIMEDOUT, bounded (105.9-135.5 ms)
    else replay, SENDRECV only
        P->>B: re-forward once within D
        P-->>C: success, 0 visible errors (144.4-238.0 ms)
    end
    Note over P,C: SEND writes are never replayed
```

Sources: `src/tether-i2c/{main.c:io_devctl,fwd.c,watch.c:watch_thread,
sup.c:do_recovery}`. Numbers (QEMU/TCG, not real hardware): A = 100 ms
(config); T-03 worst 105.5 ms; T-05 worst 146.9 ms, 0 errors;
failfast worst 105.9-135.5 ms over 10 fault runs (6 demo +
4 recovery-shot); replay worst 144.4-238.0 ms over 6 demo runs;
recovery 40-126 ms across 16 committed incidents: tests 40-64,
demos A-C 40-50 (`docs/day3-status.md`,
`bench/data/demo-day3-run{2,3}.log`), T8 73 ms, timeline run
94/126 ms (`bench/data/demo-day4-timeline.log`), run 4 108/115 ms
(`bench/data/demo-run4-*.log`), verify run 125/42 ms
(`bench/data/demo-verify.log`), recovery-shot 71/103/85/76 ms,
Day-4 suite re-run 1 up to 126 ms (`docs/day4-status.md`). Full
provenance: `docs/day7-status.md`.

### c. Supervisor state machine

```mermaid
stateDiagram-v2
    [*] --> STARTING: sup_init
    STARTING --> HEALTHY: spawn + path + init ok
    STARTING --> STARTING: attempt failed, backoff retry
    HEALTHY --> RECOVERING: watchdog age>A, or ESRCH noticed
    RECOVERING --> HEALTHY: respawn + path + init ok
    RECOVERING --> RECOVERING: attempt failed, backoff retry
    HEALTHY --> STOPPING: SIGTERM/SIGINT
    RECOVERING --> STOPPING: SIGTERM/SIGINT
    STARTING --> STOPPING: SIGTERM/SIGINT
    STOPPING --> [*]
```

Sources: states [`src/tether-i2c/tether.h:74-77`](https://github.com/EddyDeOleo/driver-tether/blob/07e4e674367027c66eb44f1f8b755c8fe89d1324/src/tether-i2c/tether.h#L74-L77);
STARTING set [`sup.c:113`](https://github.com/EddyDeOleo/driver-tether/blob/07e4e674367027c66eb44f1f8b755c8fe89d1324/src/tether-i2c/sup.c#L113),
recovered [`sup.c:304`](https://github.com/EddyDeOleo/driver-tether/blob/07e4e674367027c66eb44f1f8b755c8fe89d1324/src/tether-i2c/sup.c#L304),
failures retried [`sup.c:313-327`](https://github.com/EddyDeOleo/driver-tether/blob/07e4e674367027c66eb44f1f8b755c8fe89d1324/src/tether-i2c/sup.c#L313-L327),
noticed [`sup.c:177-178`](https://github.com/EddyDeOleo/driver-tether/blob/07e4e674367027c66eb44f1f8b755c8fe89d1324/src/tether-i2c/sup.c#L177-L178),
watchdog [`watch.c:104-119`](https://github.com/EddyDeOleo/driver-tether/blob/07e4e674367027c66eb44f1f8b755c8fe89d1324/src/tether-i2c/watch.c#L104-L119),
shutdown [`main.c:385-388`](https://github.com/EddyDeOleo/driver-tether/blob/07e4e674367027c66eb44f1f8b755c8fe89d1324/src/tether-i2c/main.c#L385-L388)
-> [`sup.c:379`](https://github.com/EddyDeOleo/driver-tether/blob/07e4e674367027c66eb44f1f8b755c8fe89d1324/src/tether-i2c/sup.c#L379).
No other states exist.

## Components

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
