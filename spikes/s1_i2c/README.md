# S1 - DDK I2C stub driver (CRITICAL)

## 1. What was tested
Whether the QNX 8.0 install contains DDK I2C material (headers, sample/stub
sources, libs, docs), and whether an I2C stub driver + client can be built
and run in the `qnxvm` VM.

## 2. Inventory: what exists in C:\Users\User\qnx800 (SDK side)

| Item | Path (under qnx800) | Notes |
|---|---|---|
| Client+driver API header | `target/qnx/usr/include/hw/i2c.h` | ONLY `*i2c*` file in all of `usr/include` (recursive search) |
| Driver framework (static) | `target/qnx/x86_64/lib/libi2c-master.a` and `target/qnx/aarch64le/lib/libi2c-master.a` | provides `T main`, needs `U i2c_master_getfuncs` |
| Client utils | `target/qnx/{x86_64,aarch64le}/bin/isend`, `isendrecv` (+`.sym`) | work, see `use` text below |
| Installed packages | `.packages/metadata` | `com.qnx.qnx800.target.bsp.i2c` (1.0.0.00043…), `com.qnx.qnx800.target.bsp.i2c.utils` (0.1.0.00006…) ARE installed |

## 3. What is MISSING (DDK verdict: NOT installed)

- NO `*ddk*` directory anywhere under `qnx800/target` or `qnx800/host`
  (recursive directory-name scan), and NO package with `ddk` in its name in
  `.packages/metadata` (full list saved in working notes; only `…net.devsddk`
  contains that substring, and it is the network-devices item, not char/I2C).
- NO `src/`, `*sample*` dirs; `target/qnx/usr/share/examples/` holds ONLY `pf/`
  (packet-filter config samples, unrelated).
- NO `i2c-*` driver binaries for x86_64 OR aarch64le (`bin/`, `sbin/`,
  `usr/` depth-2, `lib/dll/` all searched with `*i2c*`).
- NO local HTML/PDF DDK docs found (only `usr/help/eclipse/` plugin stubs).
- Guest image has NO `isend/isendrecv` (S0 `guest-bins.txt`), NO `/dev/i2c*`
  (S0 `ls-dev.txt`), and the mkqnximage `options` file has no I2C option.

**What to download/install:** UNVERIFIED from local evidence. The DDK is a
separately-licensed QNX product normally obtained through the same QNX
Software Center / QNX account portal used for the SDP (package namespace is
`com.qnx.qnx800.*`). No URL or package name for it exists anywhere in this
install, so I will NOT guess one. **But: the spike shows we do NOT need the
DDK** - the SDK already ships everything required to build a working I2C
driver (header + framework lib + utils), see below.

## 4. What we built instead (works, no DDK needed)

`stub-i2c.c` (this folder): a ~200-line software-only loopback driver that
implements ONLY `i2c_master_getfuncs()` + static helpers and links against
the SDK framework. `main()`/resmgr/dispatch come from the library
(proven by `libi2c-master-nm.txt`: `main.o: T main`, `lib.o:
U i2c_master_getfuncs`). Build:

```bat
scripts\build.bat spikes\s1_i2c\stub-i2c.c spikes\s1_i2c\stub-i2c -li2c-master -lsecpol
```

(`-lsecpol` is required: the framework references `secpol_open/close/
resmgr_attach/transition_type`; first link without it failed - see `build.log`
history. `-li2c-master` resolves from `x86_64/lib`, `-lsecpol` from
`x86_64/usr/lib`.) Build is clean: `-Wall -Wextra -std=gnu11`, exit 0,
no warnings (`build.log`).

`s1_client-i2c.c` (this folder): header-only client using `open()` +
`devctl()` with `DCMD_I2C_*` from `<hw/i2c.h>`. Build needs no extra libs
(`build-client.log`).

## 5. Driver pathname and command-line options (all verified on guest)

- Registers **`/dev/i2c0`** by default (string `/dev/i2c%d` in framework;
  observed `crw-rw---- … /dev/i2c0`, `probe-noargs.log`).
- **ALL** single-dash args (`-h -v -u 3 -b 100000 -n /dev/shadow0 -U 5 -Z`)
  and positionals are silently IGNORED; `--bogus` is silently accepted as
  `--b`+`ogus` (speed parsed by `strtol` = 0). Root cause: the framework
  option parser (`options.o`, `_i2c_options`) only examines args starting
  with `--` and dispatches on the 3rd char (`u` = unit, `b` = bus speed);
  see `options-disasm.txt` + `options-probe*.log`.
- Real options (confirmed in `options-confirm.log`):
  - `--u N` or `--uN`: unit number → `/dev/i2cN` (defaults: unit=0,
    speed=100000, from disassembly immediates). **The device name IS
    configurable via the unit.**
  - `--b N` or `--bN`: bus speed (passed to driver's `set_bus_speed`).
  - `--<other>`: `/tmp/stub-i2c: Unrecognized option '--x'`, exit, no node.
  - `--u`/`--b` with missing value: `Missing argument for '--u'`, exit.
- There is NO `use` usage message in the driver binary (`probe-help.log`).
- `isend`/`isendrecv` SDK `use` text (from host `use` on the x86_64 bins):
  `isend [-a slave] [-x] [-n name] [-r] [data (hex)]...`,
  `isendrecv [-a slave] [-x] [-n name] [-r] [-l length] [data (hex)]...`,
  `-n name` = device (default `/dev/i2c0`), `-a` = 7-bit slave, `-x` = 10-bit,
  `-r` = no STOP, `-b` = set bus speed, `-l` = rx length.

## 6. Client interface: headers + exact definitions (from hw/i2c.h)

Client includes: `<hw/i2c.h>` (which pulls `<devctl.h>`, `<stddef.h>`,
`<stdint.h>`, `<sys/platform.h>`) plus `<fcntl.h>`/`<unistd.h>` for
`open()`/`close()`.

```c
#define _DCMD_I2C   (_DCMD_MISC)
#define DCMD_I2C_SET_BUS_SPEED      (__DIOT (_DCMD_I2C, 2, unsigned))
#define DCMD_I2C_SEND               (__DIOT (_DCMD_I2C, 5, i2c_send_t))
#define DCMD_I2C_RECV               (__DIOTF(_DCMD_I2C, 6, i2c_recv_t))
#define DCMD_I2C_SENDRECV           (__DIOTF(_DCMD_I2C, 7, i2c_sendrecv_t))
#define DCMD_I2C_DRIVER_INFO        (__DIOF (_DCMD_I2C, 8, i2c_driver_info_t))
#define DCMD_I2C_STATUS             (__DIOF (_DCMD_I2C, 9, i2c_status_t))
#define DCMD_I2C_BUS_RESET          (__DION (_DCMD_I2C, 10))
#define DCMD_I2C_SENDS              (__DIOT (_DCMD_I2C, 11, i2c_send_t))
#define DCMD_I2C_REGACC             (__DIOTF(_DCMD_I2C, 12, i2c_regacc_t))
```

```c
typedef struct { _Uint32t addr; _Uint32t fmt; } i2c_addr_t;          /* 8 B */
typedef struct { i2c_addr_t slave; _Uint32t len; _Uint32t stop; } i2c_send_t; /* 16 B */
typedef struct { i2c_addr_t slave; _Uint32t send_len; _Uint32t recv_len;
                 _Uint32t stop; } i2c_sendrecv_t;                    /* 20 B */
```

Driver-side contract (`i2c_master_funcs_t`): `size` (set by framework, do not
touch), `version_info/init/fini/send/recv/abort/set_slave_addr/
set_bus_speed/driver_info/ctl/bus_reset/xfer`; the driver exports
`int i2c_master_getfuncs(i2c_master_funcs_t *funcs, int tabsize)` and fills
entries with the `I2C_ADD_FUNC` macro guarded by `tabsize`. The framework
ships static `stub_*` defaults for every entry EXCEPT `send/recv/xfer`
(`lib.o` in `libi2c-master-nm.txt`), so a driver MUST provide at least the
transfer functions. Our stub provides all 12 and sets `caps = 0`.

Empirically verified client buffer layouts (guest runs, NOT guesses):
- SEND: `[i2c_send_t 16B][len payload]`, nbytes = 16 + len.
- SENDRECV: `[i2c_sendrecv_t 20B][send_len payload]`,
  nbytes = 20 + max(send_len, recv_len); rx bytes return at buf[20..].
- DRIVER_INFO / STATUS: plain struct in/out. `devctl(fd, dcmd, buf, nbytes,
  NULL)` with NULL dev_info_ptr works.

## 7. No hardware needed + transcripts

The stub touches NO hardware (no `mmap_device_io`, no interrupts; plain
`calloc`/`memcpy`). It runs in the QEMU VM. Transcripts:

- `transactions.log`: `isend`/`isendrecv` against `/dev/i2c0` - T1..T5 ALL
  `EXIT:0`, incl. loopback bytes `Data recvd: 1h 2h a2h a3h`.
- `client-run.log`: header-only client - `DRIVER_INFO rc=0 …`,
  `SEND rc=0`, `SENDRECV … LOOPBACK OK`, `STATUS … 0x1`, `CLIENT_EXIT:0`.
- `options-confirm.log`: transaction on `/dev/i2c9` via `isendrecv -n` OK.
- Baseline without driver: `open(/dev/i2c0): No such file or directory`,
  exit 255 (stderr captured; see §8 notes).

## 8. Reproduce / notes

```bat
scripts\build.bat spikes\s1_i2c\stub-i2c.c spikes\s1_i2c\stub-i2c -li2c-master -lsecpol
scripts\deploy.bat spikes\s1_i2c\stub-i2c /tmp
ssh … '/tmp/stub-i2c --u 0 </dev/null >/tmp/stub.log 2>&1 & sleep 2; /tmp/isend -a 0x50 0x01; …'
```

- Lesson: ALWAYS fully redirect (`</dev/null >log 2>&1`) guest background
  processes, else the ssh channel stays open and the client hangs.
- Lesson: `deploy.bat` without `run` does NOT chmod; chmod +x on the guest
  before executing (client 126 incident).
- `isend` with no data args prints `no data`, exit 0; `isendrecv` with none
  prints `data:`, exit 255.
- V-3 (I2C devctl structs/headers) and V-4 (stub structure/options):
  VERIFIED. V-9 datapoint: toolchain is GCC 12.2.0 (host tool names
  `*-gcc-nm-12.2.0`, lib `.comment`/`.QNX.command.line` strings).

## 9. Conclusion

S1 GO. No DDK, no samples, no prebuilt I2C driver - but the SDK framework
(`hw/i2c.h` + `libi2c-master.a` + `isend/isendrecv`) is sufficient to build,
deploy and run a working software-only I2C driver in our VM, with a
configurable `/dev/i2cN` name and verified client transactions.
