# Baseline: direct client, no DriverTether (QEMU/TCG, not real hardware)

What happens when a client talks straight to the backend and the
backend stops: nothing recovers it, and the client blocks for as long
as the backend is stopped.

## Method

Guest script `bench/baseline.sh` (run 2026-12-10): backend alone on
`/dev/i2c1` (no proxy), `bench-client /dev/i2c1 -n 1500 -r 100`,
`slay -h` (SIGSTOP-hold, verified syntax) 2 s in, hold 8 s, `slay -u`
release, client runs to completion. Raw CSV:
`bench/data/baseline-blocked.csv` (1500 rows).

## Result

```
BASELINE backend pid=57110550, starting direct traffic
BASELINE SUMMARY n=1500 errors=0 min=232164 p50=415476 p99=995799 max=8091947870
BASELINE backend pid now=57110550 (same process, nothing restarted it)
BASELINE rows over 1s (the blocked call):
166,14542356002513,8091947870,0
```

- One call blocked **8.09 s** (the full hold), then completed with
  rc=0 after release; errors=0 because blocking is not failure here.
- Backend PID identical before/after: no supervisor, no respawn,
  no incident record. Under DriverTether the same fault cost ~0.15 s
  in T-05 (146.9 ms, M5 run); worst across all committed runs is
  238.0 ms (timeline replay), still within D = 500 ms.

## Limits (honest)

This shows the behavior of one direct `devctl` client on one stopped
resource-manager backend. It is not a claim about every possible
driver, every fault type, or every client design (a client with its
own timeout thread would behave differently). It is the correct
"without" side for this demo because the "with" side runs the same
client binary against the same backend binary through the proxy.
