# S5 - Thread pool check (resolves V-8)

## 1. What was tested
Whether a hung backend can exhaust a resource manager's thread pool:
RM with pool (lo=2, hi=3, max=4, incr=1), HANG handler sleeps 10s,
6 concurrent HANGs + 1 PING.

## 2. API grounding (verified in SDK headers)

| Symbol | Header:line |
|---|---|
| `thread_pool_attr_t` (handle/block/unblock/handler/alloc/free/attr/lo/inc/hi/max/...) | `sys/dispatch.h:230-245` |
| `thread_pool_create/start/destroy` | `sys/dispatch.h:256-258` |
| `thread_pool_control/limits`, `THREAD_POOL_CONTROL_*` | `sys/dispatch.h:260-268` |
| `THREAD_POOL_HANDLE_T/PARAM_T` (overrode PARAM to `resmgr_context_t`) | `sys/dispatch.h:217-223` |
| `resmgr_unblock` (used as `unblock_func`) | `sys/dispatch.h:106` |

Wiring used: handle=dpp, block=`resmgr_block`, handler=`resmgr_handler`,
alloc/free=`resmgr_context_alloc/free`, unblock=`resmgr_unblock`
(thin exact-signature wrappers; builds warning-free).

## 3. How to build/run

```bat
scripts\build.bat spikes\s5_pool\s5_pool.c spikes\s5_pool\s5_pool
scripts\build.bat spikes\s5_pool\s5_client.c spikes\s5_pool\s5_client
scripts\deploy.bat spikes\s5_pool\s5_pool /tmp
scripts\deploy.bat spikes\s5_pool\s5_client /tmp
scripts\deploy.bat spikes\s5_pool\exp-s5.sh /tmp
ssh … 'sh /tmp/exp-s5.sh'
```

## 4. Results (`exp-s5.sh`/`exp-s5.log`, QEMU/TCG)

- Baseline PING (idle pool): **0.7ms**.
- PING launched 2s into 6 concurrent 10s-HANGs: **50.1s** (rc=0).
- 6 HANG elapsed times: **10.0, 10.0, 20.0, 30.0, 40.1, 50.1s** (launch
  order = completion order; server logged 6 starts + 6 dones).
- So: effective concurrency looked like ~2 (first wave of 2), then ~1 at
  a time; the pool did NOT promptly grow to hi=3/max=4 (a 3rd thread
  appeared late at best; a 4th never observably did within 50s of
  continuous 3-7-deep load). Growth/shrink dynamics UNVERIFIED (would
  need timestamped server logs + `thread_pool_control` probes).

## 5. Conclusion

**Risk CONFIRMED and worse than hoped**: a few wedged handlers exhaust
the pool and stall ALL other clients (PING 0.7ms → 50s). A thread pool
does NOT protect the proxy from a hung backend — stuck threads stay
stuck (S3: no timeout/cancel unblocks them). Mitigation remains the S3
fallback: supervisor slays the hung backend, which releases every stuck
forward at once (proven in S3 `exp-death.log`).

## 6. Surprises

1. **`thread_pool_start()` RETURNS** (pool runs on its own threads) — the
   first build exited `main` right after READY, un-registering the path
   (`open` → ENOENT). Main must linger (sleep loop). Verified by fix.
2. Pool growth to maximum=4 never observably happened under sustained
   overload (see §4) — treat `maximum` as aspirational until proven.

## 7. Files

`s5_pool.c`, `s5_client.c`, `exp-s5.sh`, `exp-s5.log`,
`build-pool.log`, `build-client.log`.
