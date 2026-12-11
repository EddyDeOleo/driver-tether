#!/bin/sh
# recovery-shot: one hang + respawn in ~15 s, for the video.
# Same proxy options as tests/demo.sh phase 2 (failfast). Output is
# short (fits 120 columns, ~20 lines) and deterministic in structure.
# Prints RECOVERY-SHOT-DONE. Cleans up after itself; repeatable.
echo "=== recovery shot: one hang, one respawn (failfast, A=100ms D=500ms) ==="
sh /tmp/cleanup.sh >/dev/null 2>&1
rm -f /tmp/recshot.csv /tmp/recshot.log
/tmp/tether-i2c --public /dev/i2c0 --backend-u 1 \
    --backend-path /tmp/backend-i2c --attempt-ms 100 --deadline-ms 500 \
    --policy failfast --log /tmp/recshot.log --init "0x10=0xAA,0x11=0xBB" \
    </dev/null >/tmp/recshot-px.log 2>&1 &
sleep 3
PXP=$(sh /tmp/pidof.sh tether-i2c | head -1); PBP=$(sh /tmp/pidof.sh backend-i2c | head -1)
if [ -z "$PXP" ] || [ -z "$PBP" ]; then echo "recovery-shot: proxy/backend failed to start:"; cat /tmp/recshot-px.log; exit 1; fi
echo "--- BEFORE (proxy + backend PIDs):"
pidin -f aen 2>/dev/null | grep -E "tether-i2c|backend-i2c"
/tmp/bench-client /dev/i2c0 -n 200 -r 100 -o /tmp/recshot.csv \
    >/tmp/recshot-bench.log 2>&1 &
BENCH=$!
sleep 1
PB=$(sh /tmp/pidof.sh backend-i2c | head -1)
if [ -z "$PB" ]; then echo "recovery-shot: backend vanished before fault"; exit 1; fi
slay -h "$PB"; echo "backend HELD (SIGSTOP)"
wait "$BENCH"
S=$(grep '^SUMMARY' /tmp/recshot-bench.log)
if [ -z "$S" ]; then echo "recovery-shot: bench produced no SUMMARY:"; cat /tmp/recshot-bench.log; exit 1; fi
echo "--- AFTER (backend PID changed = respawned):"
pidin -f aen 2>/dev/null | grep -E "tether-i2c|backend-i2c"
echo "$S"
echo "incident:"; cat /tmp/recshot.log
/tmp/tetherctl report /tmp/recshot.log
sh /tmp/cleanup.sh >/dev/null 2>&1
echo RECOVERY-SHOT-DONE
