#!/bin/sh
# T-04: SIGKILL the backend mid-traffic (death). Requires: every client
# call returns within D+J; a BACKEND_DEATH incident is logged with a fast
# detection (recovery starts without waiting for A); the backend is
# respawned (pid changes); post-recovery traffic is error-free; the --init
# list was replayed (regs 0x10/0x11 read back AA BB).
# Prints T-04-PASS or T-04-FAIL. J_MS env overrides the slack (default
# 500ms, same calibration as T-03).
J_MS=${J_MS:-500}
D_MS=500
BUDGET_NS=$(( (D_MS + J_MS) * 1000000 ))
FAIL=0
sh /tmp/cleanup.sh >/dev/null 2>&1
rm -f /tmp/t04.csv /tmp/t04-bench.log /tmp/t04-incidents.log
/tmp/tether-i2c --public /dev/i2c0 --backend-u 1 \
    --backend-path /tmp/backend-i2c --attempt-ms 100 --deadline-ms 500 \
    --policy failfast --log /tmp/t04-incidents.log \
    --init "0x10=0xAA,0x11=0xBB" </dev/null >/tmp/t04-px.log 2>&1 &
sleep 3
set -- $(sh /tmp/pidof.sh backend-i2c)
PIDB=$1
if [ -z "$PIDB" ]; then echo "T-04 no backend pid"; exit 1; fi
echo "T-04 backend pid=$PIDB, starting traffic"
/tmp/bench-client /dev/i2c0 -n 1500 -r 100 -o /tmp/t04.csv \
    >/tmp/t04-bench.log 2>&1 &
BENCH=$!
sleep 3
echo "T-04 killing backend pid=$PIDB"
sh /tmp/faultforge.sh kill
sleep 4
set -- $(sh /tmp/pidof.sh backend-i2c)
PIDB2=$1
echo "T-04 backend pid now=$PIDB2"
wait $BENCH
cat /tmp/t04-bench.log
set -- $(grep '^SUMMARY' /tmp/t04-bench.log)
MAXNS=${7#max=}
echo "T-04 max_ns=$MAXNS budget_ns=$BUDGET_NS"
if [ -z "$MAXNS" ] || [ "$MAXNS" -gt "$BUDGET_NS" ]; then
    echo "T-04 bound violated"; FAIL=1
fi
if [ -z "$PIDB2" ] || [ "$PIDB" = "$PIDB2" ]; then
    echo "T-04 backend not respawned"; FAIL=1
fi
grep -q BACKEND_DEATH /tmp/t04-incidents.log || FAIL=1
OUT=$(/tmp/isendrecv -a 0x50 -n /dev/i2c0 -l 2 0x10)
echo "$OUT"
echo "$OUT" | grep -q 'aah bbh' || FAIL=1
C=$(tail -100 /tmp/t04.csv | grep -c ',0$')
if [ "$C" != 100 ]; then echo "T-04 tail errors: $C/100 ok"; FAIL=1; fi
cat /tmp/t04-incidents.log
sh /tmp/cleanup.sh >/dev/null 2>&1
if [ $FAIL -eq 0 ]; then echo T-04-PASS; else echo T-04-FAIL; fi
exit $FAIL
