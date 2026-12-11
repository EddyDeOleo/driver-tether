#!/bin/sh
# DriverTether one-command demo (~90 s). Story: WITHOUT (direct client
# blocks for the full fault) vs WITH (failfast: bounded errors; replay:
# zero visible errors). Cleans up after itself; repeatable.
# Prints DEMO-DONE. CSVs stay in /tmp for plots.
echo "=== DriverTether demo: bounded I2C recovery on QNX 8.0 x86_64 (QEMU/TCG) ==="
sh /tmp/cleanup.sh >/dev/null 2>&1
rm -f /tmp/demo-*.csv /tmp/demo-*.log
echo ""
echo "--- 1. WITHOUT DriverTether: direct client, backend held 8 s ---"
/tmp/backend-i2c --u 1 </dev/null >/tmp/demo-be.log 2>&1 &
sleep 2
P1=$(sh /tmp/pidof.sh backend-i2c | head -1)
echo "backend pid=$P1 (no proxy, no supervisor)"
/tmp/bench-client /dev/i2c1 -n 1000 -r 100 -o /tmp/demo-direct.csv \
    >/tmp/demo-direct-bench.log 2>&1 &
BENCH=$!
sleep 2
slay -h "$P1"; echo "backend HELD (SIGSTOP)"
sleep 8
slay -u "$P1"; echo "backend released"
wait "$BENCH"
S=$(grep '^SUMMARY' /tmp/demo-direct-bench.log)
echo "direct: $S   <-- one call ate the whole 8 s hold"
echo "backend pid now=$(sh /tmp/pidof.sh backend-i2c | head -1) (same process)"
echo ""
echo "--- 2. WITH DriverTether, failfast: same fault, bounded ---"
sh /tmp/cleanup.sh >/dev/null 2>&1
/tmp/tether-i2c --public /dev/i2c0 --backend-u 1 \
    --backend-path /tmp/backend-i2c --attempt-ms 100 --deadline-ms 500 \
    --policy failfast --log /tmp/demo-ff.log --init "0x10=0xAA,0x11=0xBB" \
    </dev/null >/tmp/demo-px.log 2>&1 &
sleep 3
echo "proxy pid=$(sh /tmp/pidof.sh tether-i2c | head -1) backend pid=$(sh /tmp/pidof.sh backend-i2c | head -1)"
/tmp/bench-client /dev/i2c0 -n 2000 -r 100 -o /tmp/demo-failfast.csv \
    >/tmp/demo-ff-bench.log 2>&1 &
BENCH=$!
sleep 3
PB=$(sh /tmp/pidof.sh backend-i2c | head -1)
slay -h "$PB"; echo "backend HELD (SIGSTOP)"
wait "$BENCH"
S=$(grep '^SUMMARY' /tmp/demo-ff-bench.log)
echo "failfast: $S"
echo "backend pid now=$(sh /tmp/pidof.sh backend-i2c | head -1) (respawned)"
echo "incident log:"; cat /tmp/demo-ff.log
echo ""
echo "--- 3. WITH DriverTether, replay: same fault, zero visible errors ---"
sh /tmp/cleanup.sh >/dev/null 2>&1
/tmp/tether-i2c --public /dev/i2c0 --backend-u 1 \
    --backend-path /tmp/backend-i2c --attempt-ms 100 --deadline-ms 500 \
    --policy replay --log /tmp/demo-re.log --init "0x10=0xAA,0x11=0xBB" \
    </dev/null >/tmp/demo-px.log 2>&1 &
sleep 3
echo "proxy pid=$(sh /tmp/pidof.sh tether-i2c | head -1) backend pid=$(sh /tmp/pidof.sh backend-i2c | head -1)"
/tmp/bench-client /dev/i2c0 -n 2000 -r 100 -o /tmp/demo-replay.csv \
    >/tmp/demo-re-bench.log 2>&1 &
BENCH=$!
sleep 3
PB=$(sh /tmp/pidof.sh backend-i2c | head -1)
slay -h "$PB"; echo "backend HELD (SIGSTOP)"
wait "$BENCH"
S=$(grep '^SUMMARY' /tmp/demo-re-bench.log)
echo "replay: $S"
echo "backend pid now=$(sh /tmp/pidof.sh backend-i2c | head -1) (respawned)"
echo "incident log:"; cat /tmp/demo-re.log
echo ""
set -- $(grep '^SUMMARY' /tmp/demo-ff-bench.log); M1=${7#max=}
set -- $(grep '^SUMMARY' /tmp/demo-re-bench.log); M2=${7#max=}
echo "=== worst call with DriverTether vs budget D=500ms: failfast ${M1}ns, replay ${M2}ns ==="
sh /tmp/cleanup.sh >/dev/null 2>&1
echo DEMO-DONE
