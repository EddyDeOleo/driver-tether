#!/bin/sh
# T-14: 8 concurrent bench clients with the backend hung mid-run. Every
# client stays within D+J, the backend is respawned, ATTEMPT_TIMEOUT is
# logged, and the pool serves promptly afterwards (not exhausted).
# Prints T-14-PASS or T-14-FAIL.
J_MS=${J_MS:-500}
D_MS=500
BUDGET_NS=$(( (D_MS + J_MS) * 1000000 ))
FAIL=0
sh /tmp/cleanup.sh >/dev/null 2>&1
rm -f /tmp/t14-*.csv /tmp/t14-*.log /tmp/t14-incidents.log
/tmp/tether-i2c --public /dev/i2c0 --backend-u 1 \
    --backend-path /tmp/backend-i2c --attempt-ms 100 --deadline-ms 500 \
    --policy failfast --log /tmp/t14-incidents.log \
    --init "0x10=0xAA,0x11=0xBB" </dev/null >/tmp/t14-px.log 2>&1 &
sleep 3
set -- $(sh /tmp/pidof.sh backend-i2c)
P1=$1
if [ -z "$P1" ]; then echo "T-14 no backend pid"; exit 1; fi
PIDS=""
for i in 0 1 2 3 4 5 6 7; do
    /tmp/bench-client /dev/i2c0 -n 200 -r 100 -o /tmp/t14-$i.csv \
        >/tmp/t14-$i.log 2>&1 &
    PIDS="$PIDS $!"
done
sleep 1
sh /tmp/faultforge.sh hang
for p in $PIDS; do wait $p; done
for i in 0 1 2 3 4 5 6 7; do
    set -- $(grep '^SUMMARY' /tmp/t14-$i.log)
    ERR=${3#errors=}
    MAXNS=${7#max=}
    echo "T-14 client $i errors=$ERR max_ns=$MAXNS"
    if [ -z "$MAXNS" ] || [ "$MAXNS" -gt "$BUDGET_NS" ]; then
        echo "T-14 client $i over budget"; FAIL=1
    fi
done
set -- $(sh /tmp/pidof.sh backend-i2c)
if [ -z "$1" ] || [ "$1" = "$P1" ]; then
    echo "T-14 backend not respawned"; FAIL=1
fi
grep -q ATTEMPT_TIMEOUT /tmp/t14-incidents.log || FAIL=1
/tmp/bench-client /dev/i2c0 -n 10 -r 100 -o /tmp/t14-post.csv \
    >/tmp/t14-post.log 2>&1
set -- $(grep '^SUMMARY' /tmp/t14-post.log)
ERR=${3#errors=}
MAXNS=${7#max=}
echo "T-14 post errors=$ERR max_ns=$MAXNS"
if [ "$ERR" != 0 ]; then FAIL=1; fi
if [ -z "$MAXNS" ] || [ "$MAXNS" -gt 50000000 ]; then FAIL=1; fi
cat /tmp/t14-incidents.log
sh /tmp/cleanup.sh >/dev/null 2>&1
if [ $FAIL -eq 0 ]; then echo T-14-PASS; else echo T-14-FAIL; fi
exit $FAIL
