#!/bin/sh
# T-05 (policy replay): reads in flight during a hang complete
# successfully after recovery, within D, with no error visible to the
# client. Requires: zero errors, max within D+J, backend respawned,
# ATTEMPT_TIMEOUT logged, post-recovery data correct (init AA BB).
# Prints T-05-PASS or T-05-FAIL.
J_MS=${J_MS:-500}
D_MS=500
BUDGET_NS=$(( (D_MS + J_MS) * 1000000 ))
FAIL=0
sh /tmp/cleanup.sh >/dev/null 2>&1
rm -f /tmp/t05.csv /tmp/t05-bench.log /tmp/t05-incidents.log
/tmp/tether-i2c --public /dev/i2c0 --backend-u 1 \
    --backend-path /tmp/backend-i2c --attempt-ms 100 --deadline-ms 500 \
    --policy replay --log /tmp/t05-incidents.log \
    --init "0x10=0xAA,0x11=0xBB" </dev/null >/tmp/t05-px.log 2>&1 &
sleep 3
set -- $(sh /tmp/pidof.sh backend-i2c)
PIDB=$1
if [ -z "$PIDB" ]; then echo "T-05 no backend pid"; exit 1; fi
echo "T-05 backend pid=$PIDB, starting traffic"
/tmp/bench-client /dev/i2c0 -n 1500 -r 100 -o /tmp/t05.csv \
    >/tmp/t05-bench.log 2>&1 &
BENCH=$!
sleep 3
echo "T-05 hanging backend pid=$PIDB"
sh /tmp/faultforge.sh hang
sleep 4
set -- $(sh /tmp/pidof.sh backend-i2c)
PIDB2=$1
echo "T-05 backend pid now=$PIDB2"
wait $BENCH
cat /tmp/t05-bench.log
set -- $(grep '^SUMMARY' /tmp/t05-bench.log)
ERR=${3#errors=}
MAXNS=${7#max=}
echo "T-05 errors=$ERR max_ns=$MAXNS budget_ns=$BUDGET_NS"
if [ "$ERR" != 0 ]; then echo "T-05 errors visible"; FAIL=1; fi
if [ -z "$MAXNS" ] || [ "$MAXNS" -gt "$BUDGET_NS" ]; then
    echo "T-05 bound violated"; FAIL=1
fi
if [ -z "$PIDB2" ] || [ "$PIDB" = "$PIDB2" ]; then
    echo "T-05 backend not respawned"; FAIL=1
fi
grep -q ATTEMPT_TIMEOUT /tmp/t05-incidents.log || FAIL=1
OUT=$(/tmp/isendrecv -a 0x50 -n /dev/i2c0 -l 2 0x10)
echo "$OUT"
echo "$OUT" | grep -q 'aah bbh' || FAIL=1
cat /tmp/t05-incidents.log
sh /tmp/cleanup.sh >/dev/null 2>&1
if [ $FAIL -eq 0 ]; then echo T-05-PASS; else echo T-05-FAIL; fi
exit $FAIL
