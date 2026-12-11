# Keep your app alive when a QNX driver hangs: interpose, bound, recover

A 45-60 minute hands-on tour of three QNX ideas behind DriverTether:
pathname interposition, why a plain timeout cannot rescue a client
blocked on a hung resource manager, and bounding the wait by killing
and respawning the server. You build five small programs, run each on
the real QNX 8.0 target, and watch every claim happen.

## What you will build

| Step | You run | You see |
|------|---------|---------|
| 1 | A 130-line resource manager + client | `open` + `devctl` answered with the server's PID and label |
| 2 | Two managers on one name | Last-wins by default; `_RESMGR_FLAG_BEFORE` wins regardless of order |
| 3 | A hung server + a blocked client | The client stuck in `REPLY` state; killing the server releases it with `ESRCH` |
| 4 | The same `TimerTimeout` on two paths | It fires on a raw channel (10/10 `ETIMEDOUT`) and never fires on the hung RM |
| 5 | A 200-line supervisor | Deadline passes, `SIGKILL`, respawn, blocked client released, next call works |

## What you will learn

- What `resmgr_attach`, dispatch and `iofunc` do, in plain language.
- That a second `resmgr_attach` on a taken path succeeds and takes over.
- That killing a client blocked on a wedged server does not work (the
  kill pends on the unblock) — you must kill the server.
- That `TimerTimeout` bounds raw message passing but not a forward
  stuck inside a resource manager.
- The supervisor pattern: spawn, watch a deadline, `SIGKILL`, respawn.

## What is NOT covered

The full DriverTether proxy (thread pool, policies, incident log),
real I2C hardware, and anything outside `docs/codelab/`. See
"Where this goes next" at the end.

## How to read this

Each step shows the key code excerpts and the exact commands. Complete
sources live in `code/` (already built by the driver script); identical
copies per step live in `solutions/stepN/` if you get stuck. All
outputs below are pasted from real runs (QEMU/TCG, not real hardware);
your PIDs and nanoseconds will differ.

## Prerequisites

- Windows host with QNX SDP 8.0 at `C:\Users\User\qnx800`, QEMU
  11.1.0, `git`, and OpenSSH (same setup as the main
  [README](../../README.md)).
- The `qnxvm` VM (QNX 8.0 x86_64) started via
  `C:\Users\User\qnx-vm\start-qemu.bat`, SSH on `127.0.0.1:2222`,
  key at `C:\Users\User\.ssh\id_ed25519`. If port 2222 already
  answers, the VM is running; do not start a second one.
- This repo cloned, e.g. to `C:\Users\User\driver-tether`. All
  commands below run from `docs\codelab` inside it.

Confirm the VM works:

```bat
ssh -p 2222 -i C:\Users\User\.ssh\id_ed25519 root@127.0.0.1 "uname -a"
```

Expected (your build date may differ):

```
QNX qnxvm 8.0.0 2026/10/30-09:10:05EDT x86pc x86_64
```

One driver script builds, deploys and runs everything:

```bat
codelab.bat build       &:: build all step binaries into build-cl\
codelab.bat run N       &:: deploy + run step N (1-5) on the guest
```

`run N` always redeploys first, so every step starts from a clean,
current guest. Each step ends with `STEPN-DONE` and cleans up after
itself (slays its servers), so steps are repeatable in any order.

## Step 1 — A minimal resource manager

**Goal.** Register a pathname, answer one `devctl` with your PID and a
label, and see a client print it.

**The pieces** (`code/mini_rm.c`, full file ~130 lines). A resource
manager is three things:

1. A *dispatch* — the channel your server receives messages on
   (`dispatch_create` from `sys/dispatch.h`).
2. A *pathname registration* — `resmgr_attach` (`sys/dispatch.h`)
   binds a path such as `/dev/codelab/mini` to your handler table.
   After this call, any `open()` of that path reaches your process.
3. *Handler functions* — `connect_funcs.open` for opens,
   `io_funcs.devctl` for `devctl()` calls. The `iofunc_*` helpers
   (`sys/iofunc.h`) implement the boring halves (allocate per-open
   state, default replies); you only write what is yours.

The main loop never changes in this codelab:

```c
ctp = resmgr_context_alloc(dpp);
while ((ctp = resmgr_block(ctp)) != NULL) {
    resmgr_handler(ctp);
}
```

`resmgr_block` waits for the next message, `resmgr_handler` calls
your `open`/`devctl` for it. Our `devctl` answers `MINI_DCMD_IDENT`
(a custom command built with `__DIOTF`, `devctl.h`) with a struct
holding `getpid()` and the label given on the command line:

```c
rep.ident.pid = getpid();
snprintf(rep.ident.label, sizeof(rep.ident.label), "%s", g_label);
return _RESMGR_PTR(ctp, &rep, sizeof(rep));
```

Note: the reply buffer starts with a 16-byte `struct _io_devctl_reply`
header before the payload. Without it the client gets `rc=0` with a
zeroed buffer — verified the hard way on Day 1
(`spikes/s2_rm/README.md` section 6). You do not hit the bug here
because the header is already in the code; just know it is load-bearing.

**Run it:**

```bat
codelab.bat run 1
```

**Expected output** (real run; your PID will differ):

```
READY pid=97931289 path=/dev/codelab/mini label=FIRST flags=0x0 id=0
CLIENT path=/dev/codelab/mini served-by pid=97931289 label=FIRST
STEP1-DONE
```

**Checkpoint.** The `served-by pid` equals the `READY pid`: your
client talked to your server through the pathname you registered.

**If it doesn't work.** `resmgr_attach failed`: an old server still
holds the path — the script slays leftovers first, but if you started
one by hand, run `ssh ... "slay -9 cl_mini_rm"`. `open FAILED` with
`No such file or directory`: the server died; check its log line above
`READY` (a missing `qnxsdp-env.bat` in your build session is the usual
cause — `codelab.bat` handles it, hand-rolled `qcc` calls must too).

## Step 2 — Interposition: two servers, one name

**Goal.** See that a second `resmgr_attach` on a taken path is
*allowed*, that the last registrant wins by default, and that
`_RESMGR_FLAG_BEFORE` (`sys/resmgr.h`) wins regardless of start order.

No new code: `mini_rm` takes `path`, `label`, and `none|before|after`
as arguments, and the client prints whoever serves it.

**Run it:**

```bat
codelab.bat run 2
```

**Expected output** (real run):

```
=== A(OLD, none), then B(NEW, none): last registrant wins ===
CLIENT path=/dev/codelab/mini served-by pid=98144281 label=OLD
CLIENT path=/dev/codelab/mini served-by pid=98164762 label=NEW
CLIENT path=/dev/codelab/mini served-by pid=98164762 label=NEW
=== C(BASE, none), then D(FRONT, before): BEFORE wins ===
CLIENT path=/dev/codelab/mini served-by pid=98230298 label=FRONT
CLIENT path=/dev/codelab/mini served-by pid=98230298 label=FRONT
STEP2-DONE
```

Read it as: one server serves; a second one attaches without error and
takes over (last-wins, stable across repeated calls); then with
`_RESMGR_FLAG_BEFORE` the latecomer wins even though someone was there
first. This is the whole trick behind a proxy that owns a public
device name while the real driver hides on a private one.

**Checkpoint.** Three different `served-by` labels in order OLD, NEW,
NEW, then FRONT, FRONT. Kill the winner and the previous server would
serve again (Day 1 verified this failback with a real I2C stub).

**If it doesn't work.** Labels out of order almost always means a stale
server from an interrupted run is still attached: `slay -9 cl_mini_rm`
on the guest and re-run (the script does this itself at the start, so
seeing this means the slay raced a dying process — just run again).

## Step 3 — A hung server and a blocked client

**Goal.** Watch a client block forever on a server that never replies,
see the blocked state in `pidin`, and learn the safe demo pattern
(plus one surprise: who you must kill).

**The code.** `code/hung_rm.c` is the step-1 skeleton with two trivial
commands (`code/rm_proto.h`, built with `__DION`, `devctl.h`):
`HANG`, whose handler never returns, and `PING`, which answers `EOK`
instantly as a liveness check. `code/rm_tmo.c` issues one timed
`devctl()` and prints `rc` + elapsed; a timeout of `0` means no timer
at all — a pure blocking call. Note: `devctl()` returns `0` or the
errno itself; it does not set the `errno` variable, so the client
prints only `rc`.

**Run it:**

```bat
codelab.bat run 3
```

**Expected output** (real run; QEMU/TCG, not real hardware):

```
READY pid=99176473 path=/dev/codelab/hung id=0
ping (instant):
timer armed: D=2000 ms
rm_tmo dcmd=0x5c2 rc=0(OK) elapsed_ns=841321
hang call in background (no timer, would block forever):
--- client state after 3 s (REPLY = blocked on the server):
99205146   1 tmp/cl_rm_tmo                 10r REPLY          99176473
--- killing the SERVER releases the client with ESRCH:
rm_tmo dcmd=0x5c1 rc=3(No such process) elapsed_ns=3733779645
STEP3-DONE
```

The `pidin` line is the lesson: your client sits in state `REPLY`
against the server PID — sent, delivered, never answered. The script
then kills the *server*, and the client is released with `rc=3`
(`ESRCH`, "No such process") after 3.7 s.

**The surprise we hit writing this step.** Our first script killed the
*client* to end the demo — and the client stayed alive for 30+
minutes. A `SIGKILL` to a `REPLY`-blocked client pends until the
server acknowledges the unblock, and a wedged server never does; the
kill landed only when we killed the server instead (the client then
died silently, its pending kill delivered). Lesson, applied in every
script here: **slay servers before clients.**

**Checkpoint.** `pidin` shows your client in `REPLY` state, and after
the server dies the client prints `rc=3`.

**If it doesn't work.** No `REPLY` line: the client exited early —
read its log line above (usually the server path was wrong). The run
hanging at the end means a leftover wedged server from an interrupted
run: `ssh ... "slay -9 cl_hung_rm; sleep 1; slay -9 cl_rm_tmo"` in
that order, then re-run.

## Step 4 — Why a timeout is not enough here

**Goal.** Arm the exact same `TimerTimeout` on two paths and watch it
work on one and silently never fire on the other.

**The code.** `code/hung_srv.c` is a raw channel server
(`ChannelCreate`, `MsgReceive`, `sys/neutrino.h`) that never replies.
`code/timeout_client.c` attaches (`ConnectAttach`), arms
`TimerTimeout(CLOCK_MONOTONIC, _NTO_TIMEOUT_SEND|_NTO_TIMEOUT_REPLY,
...)` with `SIGEV_UNBLOCK` (`sys/neutrino.h:908`, `sys/siginfo.h:69`),
re-arming before **every** send (the timer is one-shot), and prints a
`SUMMARY` of `elapsed - D`. The RM half reuses step 3's binaries with
`D=200 ms`.

**Run it:**

```bat
codelab.bat run 4
```

**Expected output** (real run; QEMU/TCG, not real hardware):

```
=== 4a: raw channel + TimerTimeout (works) ===
READY pid=99504153 chid=1 info=/tmp/cl-hung.info
timer armed: D=200 ms, 10 iterations
SUMMARY n=10 D_ms=200 timeouts=10 other=0 over_ns min=1787175 p50=10401150 max=26996971
=== 4b: same timer vs hung RM (does NOT fire) ===
--- 3 s later (15x past D=200 ms): client still blocked:
99565594   1 tmp/cl_rm_tmo                 10r REPLY          99553305
--- client log so far (timer line only, no result):
timer armed: D=200 ms
--- killing the SERVER releases it:
timer armed: D=200 ms
rm_tmo dcmd=0x5c1 rc=3(No such process) elapsed_ns=3702286441
STEP4-DONE
```

Part (a): 10/10 `ETIMEDOUT`, each within ~27 ms past the 200 ms
deadline — the timer works exactly as documented on a raw channel.
Part (b): the identical timer, 3 full seconds (15x the deadline), and
the client is still `REPLY`-blocked with no result. The unblock waits
for the hung server's acknowledgement, which never comes — so arming a
timeout around a resource-manager call cannot bound it. (Day 1 measured
the same on more elaborate setups; `spikes/s3_timeout/exp-raw.log`
vs `exp-send.log` / `exp-unblock1.log`.) Killing the server releases
the client with `ESRCH` again.

**Checkpoint.** `timeouts=10 other=0` in part (a); in part (b) a
`REPLY` line at 3 s and only the `timer armed` line in the log before
the kill.

**If it doesn't work.** `timeouts<10` in part (a) means the server was
missing (`ConnectAttach FAILED` above it) — re-run. Part (b) returning
early with `rc=3` means a stale dead server path: the open hit a
dangling name; slay leftovers and re-run.

## Step 5 — Bound it by killing: a tiny supervisor

**Goal.** Put steps 3 and 4 together: spawn the server, watch an
attempt deadline, `SIGKILL` the hung server, respawn it; the blocked
client is released and the next call works.

**The code** (`code/rescue.c`, ~200 lines). It `posix_spawn`s the
server (`spawn.h:69`) and waits for its path (bounded: 50 × 100 ms);
spawns one client blocked in `HANG` with stdout redirected to a log
file (`posix_spawn_file_actions_*`, `spawn.h:62,66`); sleeps past the
1 s deadline; `SIGKILL`s the server (`signal.h:100`) and reaps it with
`waitpid` (`sys/wait.h:104`), printing the kill-to-reap latency;
confirms the client was released (bounded reap, so a stuck run fails
loudly instead of hanging); respawns the server; and proves the next
call works with a `PING`. Note from Day 1 (S4): killing a `SIGSTOP`ped
process works the same way — stop does not protect from `SIGKILL`, and
`waitpid` reaps it (`spikes/s4_proclife/exp-s4.log`).

**Run it:**

```bat
codelab.bat run 5
```

**Expected output** (real run; QEMU/TCG, not real hardware):

```
server spawned pid=99876890
READY pid=99876890 path=/dev/codelab/rescue id=0
client spawned pid=99876891 (blocked in HANG)
deadline 1000 ms passed, killing server pid=99876890
server reaped status=0x9 (SIGNALED=9) kill_to_reap_ns=108233279
client released after 1136 ms, exit=0, log:
  | rm_tmo dcmd=0x5c1 rc=3(No such process) elapsed_ns=980341494
server respawned pid=99885082
READY pid=99885082 path=/dev/codelab/rescue id=0
next call (PING) against the new server:
rm_tmo dcmd=0x5c2 rc=0(OK) elapsed_ns=539684
RESCUE_OK
STEP5-DONE
```

Read it as a timeline: 1 s deadline, kill lands, server reaped as
`SIGNALED(9)`, the client that had been blocked for 980 ms is released
with `ESRCH`, a new server (new PID) answers the next call in 0.5 ms.
That is the entire DriverTether idea in one page: detection by
deadline, recovery by kill + respawn, clients always get an answer.

**Checkpoint.** `RESCUE_OK`, a `SIGNALED(9)` reap line, `rc=3` in the
client log, a changed server PID, and `rc=0` on the final `PING`.

**If it doesn't work.** `path never appeared`: the server binary is
missing `+x` or crashed — `codelab.bat deploy` sets `+x` itself, so
re-run (a hand-rolled `scp` without `chmod +x` gives `Permission
denied`). `RESCUE_STUCK`: the client was not released — report it;
on every run so far the kill has released it within milliseconds.

## What you learned

- A QNX resource manager is `dispatch_create` + `resmgr_attach` + a
  `resmgr_block`/`resmgr_handler` loop, with `iofunc` covering the
  boilerplate — about 130 lines for a working one.
- Pathnames are contested: a second attach succeeds and (by default)
  the last registrant serves; `_RESMGR_FLAG_BEFORE` pins that
  regardless of start order. That is how a proxy can own a public
  device name.
- A client of a hung server sits in `REPLY` forever; no timeout you
  arm around the call will fire, because the unblock needs the dead
  server's acknowledgement.
- Killing the *client* does not help either (the kill itself pends);
  killing the *server* releases everyone with `ESRCH`.
- A supervisor closes the loop: deadline, `SIGKILL`, respawn, verify —
  and every client call ends with an answer.

## Where this goes next

This codelab is the five ideas; the product is DriverTether itself:
the proxy owns `/dev/i2c0` with `_RESMGR_FLAG_BEFORE`, forwards to a
real I2C driver on `/dev/i2c1`, enforces a per-attempt deadline with a
watchdog over an in-flight table, and offers failfast/replay policies
with an incident log. Start at the main [README](../../README.md),
then `docs/architecture.md`, then the test suite
(`scripts\make-all.bat test`).

## Troubleshooting (real surprises from building this)

- `scp` onto a running guest binary fails (`dest open ...: Failure`).
  Always slay + `rm` first — `codelab.bat deploy` does.
- Freshly `scp`'d binaries are mode 644 (`cannot execute - Permission
  denied`). The driver runs `chmod +x` after every deploy; hand-rolled
  copies must too.
- Never `ls -l` or `stat` a path served by a stopped or wedged server
  — it hangs. Plain `ls` of the directory and `pidin` are safe.
- Long one-liner `ssh` commands (~1100+ chars) silently do nothing on
  this setup. Multi-step guest work goes in `.sh` files via `scp`
  (that is why each step has a script).
- Background guest processes need fully redirected output
  (`</dev/null >log 2>&1 &`), or a dropped SSH session can hang or
  kill them; the host side always applies the timeout, never a guest
  `(sleep N; slay ...)` subshell (those failed silently twice).
- Slay servers before clients: `SIGKILL` to a `REPLY`-blocked client
  pends until its server acknowledges the unblock (step 3).
- `devctl()` returns the errno; it does not set the `errno` variable.
  Printing `errno` after a successful `devctl` shows stale garbage
  (we hit exactly this while writing step 3).

## Known limitations

- Timings are QEMU/TCG emulation: noisy (expect ±2x run-to-run on
  sub-10 ms numbers) and slower than real hardware. Conclusions rest
  on structure (blocked vs released, error codes), not on exact
  nanoseconds.
- `clock_getres(CLOCK_MONOTONIC)` reports 1 ms on this guest, though
  consecutive `clock_gettime` deltas show sub-microsecond granularity
  (see `bench/B1.md` in the main project).
- The tutorial servers wedge on purpose (`HANG` never returns); they
  are teaching tools, not drivers. No real I2C hardware is touched.
- Tested only on QNX SDP 8.0 + the `qnxvm` QEMU target described in
  Prerequisites; other targets will differ in setup details.
