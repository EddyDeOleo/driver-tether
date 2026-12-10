# S0 - Environment sanity check

## What was tested
Re-verified the end-to-end hello-world flow using the repo scripts
(`scripts/build.bat` + `scripts/deploy.bat run`), and recorded baseline
guest facts (`uname -a`, `pidin info`, `ls -la /dev`).

Host source (not copied here): `C:\Users\User\hello-qnx\hello.c` (prints "Hello QNX!").

## How to build/run
From `C:\Users\User\driver-tether`:

```bat
scripts\build.bat C:\Users\User\hello-qnx\hello.c spikes\s0_env\hello
scripts\deploy.bat spikes\s0_env\hello /tmp run
```

VM must be running first (`C:\Users\User\qnx-vm\start-qemu.bat`, SSH on 127.0.0.1:2222).

## Raw results (files in this folder)
- `build.log` - qcc build with `-Wall -Wextra -std=gnu11`, exit 0, no warnings.
- `build-c11.log` - same source with `-Wall -Wextra -std=c11`, exit 0, no warnings
  (V-9 datapoint: strict c11 does NOT hide `stdio.h` declarations for this trivial case).
- `deploy-run.log` - scp + ssh run transcript: guest printed `Hello QNX!`, `DT_EXIT:0`.
- `uname.txt` - `QNX qnxvm 8.0.0 2026/10/30-09:10:05EDT x86pc x86_64`
- `pidin-info.txt` - `pidin info` exists and works (X86_64, 8.0.0, 21 procs, 113 threads, 2 CPUs).
- `ls-dev.txt` - full `/dev` listing; NO `i2c*` entries present.
- `guest-bins.txt` - `/bin` holds only cp/ksh/rm/sh; `/sbin` appears absent;
  `which isend isendrecv` returns NOTHING (utils not in image);
  pidin/ksh/sh resolve under `/proc/boot/`.

## Conclusion
PASS. Toolchain + VM + scripts work. Baseline recorded 2026-12-10.
