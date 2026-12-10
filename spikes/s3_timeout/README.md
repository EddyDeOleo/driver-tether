# S3 - Bounded wait on message passing (resolves V-2, CRITICAL)

## 1. What was tested
Can a client / resource manager bound how long it waits for a hung server?
Raw channel path, RM forward path, server-death behavior, and fallbacks.

## 2. API grounding (verified in SDK headers)

| Symbol | Header:line |
|---|---|
| `TimerTimeout(clockid,flags,notify,ntime,otime)` | `sys/neutrino.h:908-909` |
| `_NTO_TIMEOUT_SEND/_NTO_TIMEOUT_REPLY` | `sys/neutrino.h:122-123` |
| `SIGEV_UNBLOCK`, `struct sigevent.sigev_notify` | `sys/siginfo.h:69,84-85` |
| `ChannelCreate/ConnectAttach/MsgSend/MsgReply/MsgInfo` | `sys/neutrino.h:732-783` |
| `ND_LOCAL_NODE` | `sys/neutrino.h:1025` |
| `_NTO_CHF_UNBLOCK` (0x0002) | `sys/neutrino.h:515` |
| `_IO_CLOSE` = 0x116 (counted in enum) | `sys/iomsg.h:83-118` |
| `devctl()` = single `MsgSendv`, NO retry loop (disassembled) | `libc.so.6` `devctl` |

## 3. How to build/run

```bat
scripts\build.bat spikes\s3_timeout\s3_hung.c spikes\s3_timeout\s3_hung
scripts\build.bat spikes\s3_timeout\s3_client.c spikes\s3_timeout\s3_client
... (same for s3_hungrm/s3_proxy/s3_rmclient/s3_hung2/s3_rmtmo/s3_cancel/s3_t1)
scripts\deploy.bat spikes\s3_timeout\s3_hung /tmp
... etc, then scripts\deploy.bat spikes\s3_timeout\exp-raw.sh /tmp
ssh … 'sh /tmp/exp-raw.sh'
```

All builds clean (`-Wall -Wextra -std=gnu11`). Run scripts that can hang
are executed DETACHED (`… &`, output to /tmp file) and peeked afterwards;
foreground runs that hung were terminated host-side (which also wipes the
guest-side foreground processes — see §6.7).

## 4. Results

### 4a. Raw path: TimerTimeout WORKS (`exp-raw.sh`/`exp-raw.log`)

60 iterations, D=200ms, hung raw server (`ChannelCreate(0)`):

- ALL 60: `rc=-1 errno=260 (Connection timed out)` — `ETIMEDOUT`.
- `(elapsed - D)`: **min=0.94ms p50=2.06ms p99=3.30ms max=3.30ms** (QEMU/TCG).
- `clock_getres(CLOCK_MONOTONIC)` = 1ms.
- `CLOCK_MONOTONIC` accepted by `TimerTimeout` (no REALTIME fallback needed).
- Timer is ONE-SHOT per arming: re-arm before every call (a no-re-arm
  probe hung and had to be slain — proof). Re-arm rc=0 normally; rc=80
  (benign, send still timed out) when a timer was already pending.
- Server got all 60 (rcvid=1 reused on one coid), replied to none, stayed
  alive in RECEIVE. Fresh `ConnectAttach` after server death: `ESRCH`
  ("No such process").

### 4b. RM path: direct TimerTimeout FAILS (`exp-bisect`, `exp-send`)

Proxy handler: `TimerTimeout(200ms,SEND|REPLY,UNBLOCK)` + forward to hung RM:

- libc `devctl()` forward: HUNG (proxy in REPLY for minutes, no ETIMEDOUT).
- RAW `MsgSend` forward of a hand-built `_IO_DEVCTL`: HUNG identically.
- SEND-state (never-received) PING to wedged RM: HUNG too (`exp-send.sh`
  never completed; terminated host-side after 90s+).
- `pthread_cancel` of the blocked worker + `pthread_join`: HUNG 45s+
  (`exp-cancel-rm.log` truncated right after "cancelling..." — join never
  returned).

Root cause (isolated, §4c): RM dispatch channels behave as
`_NTO_CHF_UNBLOCK` — a client's unblock (timer OR cancel) pends until the
server ACKs it; a wedged server never ACKs, so the waiter hangs forever.
`devctl()` has no retry loop (disassembly), so this is kernel unblock-ack
semantics, not a libc artifact.

### 4c. Isolation proof: `_NTO_CHF_UNBLOCK` on a raw channel

Same wedged server, only the channel flag differs (`s3_hung2.c`):

- `ChannelCreate(0)`: 3/3 `ETIMEDOUT` @ ~200ms (`exp-unblock0.log`).
- `ChannelCreate(_NTO_CHF_UNBLOCK)`: client hung (no output in 30s+;
  terminated; `exp-unblock1.log` empty by design — the hang IS the data).

### 4d. T1: server thread + RAW target FIRES (`exp-t1.sh`, in bisect log era)

Same proxy handler thread, raw `MsgSend` to the RAW hung channel (not RM):
3/3 `ETIMEDOUT`, elapsed ~272-302ms (~70-100ms over D — TCG/devctl-roundtrip
overhead on single samples, vs ~2ms p50 raw-to-raw). All processes back to
RECEIVE. ⇒ The thread being a server is FINE; the TARGET's channel flag is
what matters.

### 4e. Death unblocks everything (`exp-death.sh`/`exp-death.log`)

Stuck chain (backend NANOSLEEP ← proxy REPLY ← client REPLY) + `slay -9`
the backend: waiting client completed at ~3.6s (3s sleep + death handling)
with `rc=3` (`ESRCH`); proxy's NEXT forward failed FAST (`ESRCH` in
0.9ms); proxy alive (unknown-dcmd probe answered `ENOTTY` in 0.9ms).

### 4f. Hung-server leftovers (item 4)

- Raw: all sends received (same rcvid=1), none replied; server unaffected.
- Client death WITHOUT `ConnectDetach` (exit or slay): server receives one
  `_IO_CLOSE` (first byte 0x16) message; clean `ConnectDetach`: nothing.
- RM: wedged handler holds the thread; later sends queue unreceived.

## 5. Conclusion

**Direct TimerTimeout: FAILED for RM forwards (but works raw). Fallback:
GO via supervisor-slay.** Validated product design: proxy forwards
synchronously; a supervisor (S4) detects the wedge (stale heartbeat over a
plain `ChannelCreate(0)` side channel, which always answers — T1 proves
server threads CAN use timeouts on raw channels) and slays the hung
backend; the proxy's in-flight forward then fails `ESRCH` immediately,
the proxy reports the error, the backend is respawned. `pthread_cancel`
is NOT a fallback (pends like the timer). Item 5's "watchdog thread that
forces the caller to return": FAILED as cancel; REDIRECTED to
supervisor-slay, which is proven. Per the brief's GO rules this is still GO.

## 6. Surprises

1. **UNBLOCK-ack is the whole story** (§4b-4d). Timeouts don't compose
   through RM chains when a server wedges.
2. **`_IO_CLOSE` (0x116) ghost** on client death without detach (§4f).
3. Ghost `rcvid=1` reused for all sequential sends on one coid.
4. `TimerTimeout` re-arm rc=80 (pending) vs 0 (fired) — benign either way.
5. `devctl()` returns the errno as its VALUE; libc `errno` after it is
   stale (we saw 25/`ENOTTY` after successes — client-printing bug, fixed
   by reporting rc only).
6. T1 over-D (~70-100ms, n=3) dwarfs raw p50 (~2ms, n=60) — TCG noise on
   tiny samples, or resmgr-roundtrip cost; UNVERIFIED which.
7. Host session terminate also wipes guest foreground processes (SIGHUP/
   group kill); backgrounded+redirected ones survive clean ssh exits.
8. Watchdog `(sleep N; slay …)` subshells twice failed to slay (cause
   UNVERIFIED); interactive slays always worked. Detached-background +
   peek is the reliable pattern for hang-risky steps.
9. `ls`/`stat` on a path served by a wedged single-threaded RM HANGS
   (stat queues behind the stuck handler) — use `ls` without `-l`, or
   avoid listing stuck paths.

## 7. Files

`s3_hung.c` (raw hung), `s3_client.c` (60-iter timer), `s3_hungrm.c` (RM
backend), `s3_proxy.c` (FWD/FWD2/FWD3/PINGFWD/IDENT), `s3_rmclient.c`,
`s3_hung2.c` (flag test), `s3_rmtmo.c` (1-shot timed devctl), `s3_cancel.c`
(cancel test), `s3_t1.c` (T1 client), `s3_proto.h`, `exp-{raw,rm,bisect,
t1.sh-only,unblock,send,death}.(sh|log)`, `exp-cancel-rm.log` (direct
ssh, no .sh) + `build-*.log`. NOTE: `exp-rm.sh` is the original full RM
script (kept); its phases were re-run as the focused scripts after the hang
discovery. Hang-run `.log` files are TRUNCATED AT THE HANG POINT by
host-side terminate (the truncation IS the data: no timeout fired, no
further output ever came).
