# Codelab status: "Keep your app alive when a QNX driver hangs"

Bonus-prize tutorial. Lives at `docs/codelab/README.md` (+ `code/`,
`scripts/` via `codelab.bat`, `solutions/stepN/`, `logs/`).

## What was verified

- Every step executed on the real QNX 8.0 x86_64 QEMU target, first
  from the working copy (during writing) and then start-to-finish
  from a FRESH CLONE (`$env:TEMP\dt-codelab`) following ONLY
  `docs/codelab/README.md`: `codelab.bat run 1..5` all ended
  `STEPN-DONE`, outputs matched the pasted text (labels, REPLY
  states, rc=3 releases, 10/10 timeouts, RESCUE_OK).
- Fresh-clone logs committed: `docs/codelab/logs/step1..5.log`.
- Every API named in the tutorial re-verified in the SDK headers
  before writing (TimerTimeout :908, ChannelCreate :732,
  ConnectAttach :739, MsgSend :759, MsgReceive :775,
  _NTO_TIMEOUT_* :122-123 in `sys/neutrino.h`; `posix_spawn*` :62-69
  in `spawn.h`; `_RESMGR_FLAG_BEFORE` :222 in `sys/resmgr.h`;
  `__DION`/:129, `__DIOTF`/:127, `_DCMD_MISC`/:109 in `devctl.h`;
  `waitpid` :104 in `sys/wait.h`; SIGKILL :100, SIGSTOP :116 in
  `signal.h`; SIGEV_UNBLOCK in `sys/siginfo.h:69`).
- Markdown hygiene: 30 code fences (balanced), 15 headings; GitHub
  blob page fetched (200 OK) with rendered headings/code confirmed.
- Two real bugs found and fixed during verification: (1) killing a
  REPLY-blocked client pends while its server is wedged (30+ min
  observed) — scripts now slay servers first, lesson added to step 3
  and Troubleshooting; (2) `devctl()` does not set `errno` — client
  prints only `rc` now.
- `solutions/` verified byte-identical to `code/` (SHA-256 per file).

## Wall time

Machine time for all 5 steps from a clean clone: ~5 minutes (116 s
for steps 2-5 plus first build in step 1). Reader time: the advertised
45-60 minutes (reading + following along); the README never asks the
reader to type more than one command per step.

## Cut from the plan (and why)

- Full BEFORE/AFTER 6-case matrix (S2's B1-B6): cut to 2 scenarios
  (last-wins, BEFORE-wins) to fit the time box; full matrix stays
  cited in `spikes/s2_rm/README.md`.
- Raw-channel no-re-arm persistence probe: cut — S3 already proved
  one-shot semantics by hanging, and a deliberate hang adds reader
  risk for no new lesson; the tutorial states one-shot + re-arms.
- No other cuts; all 5 steps, troubleshooting, and limitations stand.

## Could not verify

- Pixel-level browser rendering of the GitHub page (confirmed served
  + headings/code/tables present in fetched HTML; constructs used are
  standard GitHub markdown).
- Reader comprehension by a true beginner (no test reader available);
  mitigated with per-step checkpoints and "if it doesn't work" notes
  taken from failures actually hit.
