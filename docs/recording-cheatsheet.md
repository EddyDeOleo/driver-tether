# Recording cheat sheet (demo video)

Everything below comes from `scripts\demo.bat` + `tests/demo.sh` and a
real timed run (2026-12-11, QEMU/TCG, not real hardware). Timings move
with host load; structure does not.

## 1. Cold start: exact commands in order

Run from the repo root on the Windows host.

```bat
:: 1. VM check (~5 s). If port 2222 answers, the VM is up; do NOT
::    start a second one. Only if it refuses: run start-qemu.bat
::    and wait up to ~3 min for boot.
ssh -p 2222 -i C:\Users\User\.ssh\id_ed25519 -o ConnectTimeout=5 root@127.0.0.1 "uname -a"
```

```bat
:: 2. Deploy: rebuilds everything, copies to /tmp, sets +x (~86 s measured)
scripts\make-all.bat deploy
```

```bat
:: 3. Demo (~130 s measured, see phase table). Prints DEMO-DONE.
scripts\demo.bat
```

No manual `qnxsdp-env.bat`: both scripts activate the environment
themselves. Total from a running VM: about 3.5 minutes.

## 2. What appears on screen, per phase

No full host transcript was kept for this run (`demo-timed.log`
was deleted after timing and is not reconstructed). The per-phase
output below is quoted from that run; every number cross-checks
against committed evidence: `bench/data/demo-run4-*.log`,
`bench/data/demo-run4-*.csv`, `bench/data/demo-verify.log`.
PIDs and nanoseconds differ every run; banners and structure
are fixed.

### Banner + phase 1 WITHOUT (0:00-0:28, ~28 s)

```
=== DriverTether demo: bounded I2C recovery on QNX 8.0 x86_64 (QEMU/TCG) ===

--- 1. WITHOUT DriverTether: direct client, backend held 8 s ---
backend pid=113197081 (no proxy, no supervisor)
backend HELD (SIGSTOP)
backend released
direct: SUMMARY n=1000 errors=0 ... max=8221456171   <-- one call ate the whole 8 s hold
```

Narration line: *"one call ate the whole 8 s hold"* — the direct
client blocked for as long as the backend was stopped (8.22 s this
run; 8.09-8.37 s across 3 runs, 8 s hold each), then completed with
rc=0. Nothing restarted (same PID before/after).

### Phase 2 WITH, failfast (0:28-1:17, ~49 s)

```
--- 2. WITH DriverTether, failfast: same fault, bounded ---
proxy pid=113393689 backend pid=113401883
backend HELD (SIGSTOP)
failfast: SUMMARY n=2000 errors=6 ... max=112041893
seq=0 t=41696318ms type=ATTEMPT_TIMEOUT op=0xc0140507 A=100ms D=500ms recovery=108ms outcome=0
```

Narration line: the `seq=0 ... ATTEMPT_TIMEOUT ... recovery=108ms`
incident line — fault detected at A=100 ms, backend respawned, 6
bounded errors, worst call 112.0 ms vs the 500 ms budget.

### Phase 3 WITH, replay (1:17-2:05, ~48 s)

```
--- 3. WITH DriverTether, replay: same fault, zero visible errors ---
proxy pid=113647641 backend pid=113655835
backend HELD (SIGSTOP)
replay: SUMMARY n=2000 errors=0 ... max=231857753
seq=0 t=41745270ms type=ATTEMPT_TIMEOUT op=0xc0140507 A=100ms D=500ms recovery=115ms outcome=0
=== worst call with DriverTether vs budget D=500ms: failfast 112041893ns, replay 231857753ns ===
DEMO-DONE
```

Narration line: `errors=0` with `max=231857753` — the read was
retried within budget; zero client-visible errors. (Noisier than the
Day-3 runs' 144-155 ms; same structure, all inside D.)

## 3. Incident log + tetherctl (verified this session)

The demo writes `/tmp/demo-ff.log` (failfast phase) and
`/tmp/demo-re.log` (replay phase). Show one with:

```bat
ssh -p 2222 -i C:\Users\User\.ssh\id_ed25519 root@127.0.0.1 "/tmp/tetherctl report /tmp/demo-ff.log"
```

Real output:

```
SEQ   TYPE            OP         A      D      RECOVERY  OUTCOME T(ms)
0     ATTEMPT_TIMEOUT 0xc0140507 100    500    108       0       41696318
1 incident(s) from /tmp/demo-ff.log
```

## 4. Outside-the-demo shots (verified this session)

Environment proof:

```bat
ssh -p 2222 -i C:\Users\User\.ssh\id_ed25519 root@127.0.0.1 "uname -a"
```

```
QNX qnxvm 8.0.0 2026/10/30-09:10:05EDT x86pc x86_64
```

Recovery proof (proxy PID stable, backend PID renumbered) is now
a reproducible script — same proxy options as demo phase 2, ~24 s
wall, output fits 120 columns (~16 lines). Run:

```bat
scripts\recovery-shot.bat
```

Real output (run 1 of 3, all three identical in structure;
full transcript: `bench/data/recovery-shot-run1.log`):

```
=== recovery shot: one hang, one respawn (failfast, A=100ms D=500ms) ===
--- BEFORE (proxy + backend PIDs):
116903961 116817944 tmp/tether-i2c
116912155 116903961 tmp/backend-i2c
backend HELD (SIGSTOP)
--- AFTER (backend PID changed = respawned):
116903961 116817944 tmp/tether-i2c
117039132 116903961 tmp/backend-i2c
SUMMARY n=200 errors=4 min=436570 p50=3939027 p99=14051277 max=121273119
incident:
# tether-i2c incidents (CLOCK_MONOTONIC ms)
seq=0 t=47037088ms type=ATTEMPT_TIMEOUT op=0xc0140507 A=100ms D=500ms recovery=71ms outcome=0
SEQ   TYPE            OP         A      D      RECOVERY  OUTCOME T(ms)
0     ATTEMPT_TIMEOUT 0xc0140507 100    500    71        0       47037088
1 incident(s) from /tmp/recshot.log
RECOVERY-SHOT-DONE
```

(`pidin` padding trimmed here for readability; raw lines are
~111 chars and fit. Runs 2-3: same structure, errors 6/5,
max 116.5/120.1 ms, recovery 103/85 ms — TCG noise only.)

## 5. Do NOT do on camera

- `ls -l` or `stat` on `/dev/i2c0` or `/dev/i2c1` while a server is
  stopped or wedged — it hangs. Plain `ls /dev` and `pidin` are safe.
- `slay` without `-9`/name check near a blocked client: killing a
  `REPLY`-blocked client pends until its server goes away — on camera
  it looks like nothing happens. The demo only ever kills servers.
- Bare `pidin` (no filter): pages of system processes. Always pipe
  through `grep -E "tether-i2c|backend-i2c"`.
- `cat` on a per-call CSV (`/tmp/demo-*.csv`, 2000 lines): scrolls
  forever. Quote the one-line `SUMMARY` instead.
- `scripts\make-all.bat test`: the full suite takes ~30 minutes —
  never on camera; the demo is the video artifact.
- Long ad-hoc `ssh` one-liners (~1100+ chars silently do nothing):
  keep on-camera commands to one short remote command each.

## 6. Terminal setup for 1080p

- Window 120 columns × 30 rows, font Consolas or Cascadia Mono
  16-18 pt, light text on dark background, no transparency.
- Longest demo line measured: 118 chars (the phase-1 `SUMMARY` +
  its `<-- one call...` annotation, in committed
  `bench/data/demo-verify.log`) — fits a 120-column window with
  2 chars to spare, no wrapping at the suggested sizes.
- `pidin -f aen` lines are ~111 chars with padding: fit.
- `tetherctl report` table is 76 chars wide: fit.
- Nothing in the demo or recovery-shot output wraps at 120
  columns (verified from the committed transcripts). If your
  recorder crops to 16:9 safe area, keep the window left-aligned;
  all key lines start at column 0.

## 7. Edit plan (note)

Suggested cuts from the recordings: ~12 s of demo phase 1
(direct client blocked), ~30 s of phase 2 (failfast recovery +
incident line), ~22 s of phase 3 (replay, `errors=0`), plus the
recovery-shot take (~24 s raw) for the PID before/after. Keep
the `seq=0 ... ATTEMPT_TIMEOUT` line and one `tetherctl report`
table on screen; they are the on-camera proof.
