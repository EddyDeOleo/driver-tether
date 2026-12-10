# S2 - Pathname interposition (resolves V-1)

## 1. What was tested
Can a proxy resource manager occupy the public pathname while the backend
lives under a private name? Minimal RM `s2_rm` (open/close + one ident
devctl returning pid+label) vs duplicate registrations, BEFORE/AFTER attach
flags, and the real S1 stub driver.

## 2. API grounding (all names/signatures verified in SDK headers)

| Symbol | Header:line |
|---|---|
| `dispatch_create` | `sys/dispatch.h:186` |
| `resmgr_attach` (+`resmgr_attr_t`) | `sys/dispatch.h:92-103` |
| `resmgr_context_alloc/block/handler` | `sys/dispatch.h:104-107` |
| `iofunc_func_init`, `iofunc_attr_init`, `iofunc_ocb_calloc` | `sys/iofunc.h:464,510,505` |
| `iofunc_open_default`, `iofunc_devctl_default` | `sys/iofunc.h:480,474` |
| `resmgr_connect/io_funcs_t`, `_RESMGR_*_NFUNCS` | `sys/resmgr.h:154-209` |
| `_RESMGR_PTR/_RESMGR_NPARTS/_RESMGR_NOREPLY` | `sys/resmgr.h:211-217` |
| `_RESMGR_FLAG_BEFORE/AFTER/...` | `sys/resmgr.h:222-230` |
| `io_devctl_t`, `_io_devctl_reply` | `sys/iomsg.h:581-601` |
| `_FTYPE_ANY` | `sys/ftype.h:31` |
| `__DIOTF`, `_DCMD_MISC`, `devctl()` client call | `devctl.h:109,127` |

`s2_rm` usage: `s2_rm [path] [label] [none|before|after]`.
`s2_client` usage: `s2_client [path]` → prints serving pid+label.

## 3. How to build/run

```bat
scripts\build.bat spikes\s2_rm\s2_rm.c spikes\s2_rm\s2_rm
scripts\build.bat spikes\s2_rm\s2_client.c spikes\s2_rm\s2_client
scripts\deploy.bat spikes\s2_rm\s2_rm /tmp
scripts\deploy.bat spikes\s2_rm\s2_client /tmp
scripts\deploy.bat spikes\s2_rm\exp-a.sh /tmp
ssh … 'sh /tmp/exp-a.sh'   # similarly exp-b.sh, exp-c.sh
```

(Builds clean: `-Wall -Wextra -std=gnu11`, exit 0 — `build.log`,
`build-client.log`. Multi-step experiments run as guest `.sh` scripts
because long one-liner ssh commands proved unreliable here — see §6.)

## 4. Results

### (a) Two instances, SAME path, flags=none (`exp-a.sh`/`exp-a.log`)

| Step | Setup | Served by |
|---|---|---|
| A1 | A alone | AAA |
| A2 | A then B (2nd attach ACCEPTED, not rejected) | BBB ×3 (stable) |
| A3 | kill A | BBB (undisturbed) |
| A4 | fresh: B then A | AAA ×2 (stable) |

Second registration is ALLOWED; **LAST registrant wins**, stable, order
matters as last-wins.

### (b) BEFORE/AFTER precedence (`exp-b.sh`/`exp-b.log`, all 2/2 stable)

| Case | First | Second | Winner |
|---|---|---|---|
| B1 | A(none) | B(before) | **BBB** — later BEFORE wins |
| B2 | A(before) | B(none) | **AAA** — earlier BEFORE keeps it |
| B3 | A(none) | B(after) | **AAA** — AFTER loses |
| B4 | A(after) | B(none) | **BBB** — later none beats earlier AFTER |
| B5 | A(before) | B(before) | **AAA** — within BEFORE, FIRST wins |
| B6 | A(after) | B(after) | **BBB** — within AFTER/none, LAST wins |

Rule: BEFORE > none > AFTER across classes; ties break last-wins except
within BEFORE (first wins).

### (c) Proxy + real stub backend (`exp-c.sh`/`exp-c.log`)

- C1: stub `--u 9` (private `/dev/i2c9`) + proxy fresh on `/dev/i2c0`:
  public name → PROXY; `isendrecv -n /dev/i2c9` loopback OK (backend
  reachable); `isend -n /dev/i2c0` → clean failure (`data: 1h`, exit 255).
- C2: stub FIRST on `/dev/i2c0` (baseline `isend` exit 0), proxy with
  BEFORE second → public name → PROXY (true shadowing); kill proxy →
  `isend` exit 0 again (clean failback to stub).
- C3: stub first + proxy NONE second → PROXY wins ⇒ the I2C framework
  registers none/after-class (not BEFORE). A later proxy always wins;
  with BEFORE it wins in EVERY order (B1+B2).

## 5. Conclusion

**Plan A viable (proxy can own the public name).** Duplicate attaches are
allowed; last-wins by default; `_RESMGR_FLAG_BEFORE` makes the proxy win
regardless of start order; killing the proxy fails back to the backend.
Guest left clean (no `/dev/i2c*`, no `s2_rm`/`stub-i2c` running).

## 6. Surprises (details + evidence)

1. **devctl replies need a 16-byte header.** Returning just the payload via
   `_RESMGR_PTR` gives the client rc=0 with a ZERO-FILLED buffer (verified
   repeatedly). Working shape (copied from `libi2c-master.a` send.o and
   verified): one `_RESMGR_PTR` part = `[struct _io_devctl_reply
   {0,0,nbytes,0}][payload]`. Client then receives the payload.
2. **Custom `read()` payload replies never arrived** (client got EOF even
   though server `MsgReply(rcvid,EOK,22B)` returned 0 to a live rcvid with
   dstmsglen=255 — traced pid-to-pid). Status-only replies (open/EOF)
   deliver fine. Root cause NOT chased (devctl unblocked the spike); open
   puzzle for later — see day1-findings.
3. **Second `resmgr_attach` on a taken path SUCCEEDS** (no EEXIST-style
   rejection) and takes over — the enabling fact for Plan A.
4. **Within-BEFORE tiebreak is first-wins** (B5), unlike none/after
   (last-wins). No product impact (we use a single BEFORE proxy).
5. **Host workflow:** long one-liner ssh commands (~1100+ chars) silently
   produced NO output/execution (3 occurrences); guest `.sh` scripts via
   scp are reliable — hence `exp-*.sh`. Also: scp onto a RUNNING guest
   binary fails (`dest open …: Failure`); slay+rm first.

## 7. Files

`s2_rm.c`, `s2_client.c`, `s2_proto.h`, `exp-{a,b,c}.sh`,
`exp-{a,b,c}.log`, `build.log`, `build-client.log`.
