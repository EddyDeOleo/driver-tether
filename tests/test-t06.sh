#!/bin/sh
# T-06 (policy failfast): a call arriving during recovery fails
# immediately (far below A=100ms) with the identifiable EAGAIN (11).
# Method: a background hold loop keeps every backend stopped, so once the
# watchdog kills the hung backend the supervisor's recovery stalls (open
# or init blocks on the stopped respawn) with the state stuck at
# RECOVERING; a timed single-shot probe must then fail immediately.
# Prints T-06-PASS or T-06-FAIL.
FAIL=1
sh /tmp/cleanup.sh >/dev/null 2>&1
INIT=$(i=0; while [ $i -lt 64 ]; do printf "%d=%d," $i $i; i=$((i+1)); done)
/tmp/tether-i2c --public /dev/i2c0 --backend-u 1 \
    --backend-path /tmp/backend-i2c --attempt-ms 100 --deadline-ms 500 \
    --policy failfast --init "$INIT" </dev/null >/tmp/t06-px.log 2>&1 &
sleep 3
set -- $(sh /tmp/pidof.sh backend-i2c)
P1=$1
if [ -z "$P1" ]; then echo "T-06 no backend pid"; exit 1; fi
while :; do slay -h backend-i2c 2>/dev/null; done &
LOOP=$!
slay -h "$P1"
/tmp/bench-client /dev/i2c0 -n 1 -o /tmp/t06-trig.csv \
    >/tmp/t06-trig.log 2>&1
/tmp/bench-client /dev/i2c0 -n 1 -o /tmp/t06.csv \
    >/tmp/t06-bench.log 2>&1
kill -9 $LOOP 2>/dev/null
slay -u backend-i2c 2>/dev/null
sleep 2
set -- $(grep '^SUMMARY' /tmp/t06-bench.log)
ERR=${3#errors=}
MAXNS=${7#max=}
LINE=$(cat /tmp/t06.csv)
RC=${LINE##*,}
echo "T-06 errors=$ERR rc=$RC max_ns=$MAXNS"
if [ "$ERR" = 1 ] && [ "$RC" = 11 ] && [ -n "$MAXNS" ] &&
   [ "$MAXNS" -lt 50000000 ]; then
    FAIL=0
fi
OUT=$(/tmp/isendrecv -a 0x50 -n /dev/i2c0 -l 1 0x00)
echo "$OUT"
sh /tmp/cleanup.sh >/dev/null 2>&1
if [ $FAIL -eq 0 ]; then echo T-06-PASS; else echo T-06-FAIL; fi
exit $FAIL
