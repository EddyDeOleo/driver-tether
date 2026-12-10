# S4 - Process lifecycle and signals (resolves V-7)

## 1. What was tested
Spawn, death detection, hang detection and kill: `posix_spawn` +
waiter-thread `waitpid`, `SIGKILL` latency/status, `SIGSTOP` semantics +
`SIGKILL`-on-stopped, 100× respawn leak check. All as root (uid=0, euid=0
printed by the supervisor).

## 2. API grounding (verified in SDK headers)

| Symbol | Header:line |
|---|---|
| `posix_spawn(pid,path,actions,attr,argv,envp)` | `spawn.h:69-75` |
| `waitpid / WNOHANG / WUNTRACED` | `sys/wait.h:104,52-53` |
| `SIGKILL`/`SIGSTOP`/`SIGCONT` = 9/23/25 | `signal.h:100,116,118` |
| `WIFEXITED/WIFSIGNALED/WTERMSIG` | `sys/wait.h` (used; compiles clean) |

## 3. How to build/run

```bat
scripts\build.bat spikes\s4_proclife\s4_child.c spikes\s4_proclife\s4_child
scripts\build.bat spikes\s4_proclife\s4_supervisor.c spikes\s4_proclife\s4_supervisor
scripts\deploy.bat spikes\s4_proclife\s4_child /tmp
scripts\deploy.bat spikes\s4_proclife\s4_supervisor /tmp
scripts\deploy.bat spikes\s4_proclife\exp-s4.sh /tmp
ssh … 'sh /tmp/exp-s4.sh'
```

Builds clean (`-Wall -Wextra -std=gnu11`; pthread needs no extra libs).

## 4. Results (`exp-s4.sh`/`exp-s4.log`, QEMU/TCG timings)

- **kill**: `SIGKILL` → waiter-thread reaped in join=15.1ms /
  waiter=11.8ms; status `0x9 SIGNALED(9)` — as expected.
- **stop**: after `SIGSTOP`, waiter silent for 2s and `WNOHANG`=0
  (stopped child correctly NOT reported without `WUNTRACED`);
  `SIGKILL`-on-stopped → reaped in 4.0ms, `SIGNALED(9)`. Stopped
  processes CAN be killed and reaped.
- **respawn ×100**: all cycles `SIGNALED(9)`; per-cycle
  (spawn+create+kill+join) **min=26.1ms p50=34.7ms max=65.4ms**.
  `posix_spawn` is heavy under TCG (~35ms) — fine for rare supervisor
  restarts; real HW will be faster.
- **leaks**: `pidin` process count 116 → 116; `s4_child` leftovers 0;
  defunct/zombie lines 0. No leaks, no zombies (every death reaped by
  the waiter thread).

## 5. Conclusion

V-7 VERIFIED. Root can spawn, stop-inspect, kill (incl. stopped) and reap
with millisecond latencies; 100 respawn cycles are leak-free. Supervisor
design for the S3 fallback (slay + respawn hung backend) is fully workable.

## 6. Files

`s4_child.c`, `s4_supervisor.c`, `exp-s4.sh`, `exp-s4.log`,
`build-child.log`, `build-sup.log`.
