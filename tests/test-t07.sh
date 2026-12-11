#!/bin/sh
# T-07 (policy replay): a write in flight during a fault fails and is NOT
# replayed. Proof 1: the 0xFE write counter rises by at most 1 across the
# fault (0 = killed before consume, 1 = consumed once; 2 would be a
# replay). Proof 2: reg 0x20 does not show the written byte afterwards
# (a replay would rewrite it into the fresh backend).
# Prints T-07-PASS or T-07-FAIL.
J_MS=${J_MS:-500}
D_MS=500
BUDGET_NS=$(( (D_MS + J_MS) * 1000000 ))
FAIL=0
sh /tmp/cleanup.sh >/dev/null 2>&1
rm -f /tmp/t07.csv /tmp/t07-bench.log
/tmp/tether-i2c --public /dev/i2c0 --backend-u 1 \
    --backend-path /tmp/backend-i2c --attempt-ms 100 --deadline-ms 500 \
    --policy replay --init "0x10=0xAA" </dev/null >/tmp/t07-px.log 2>&1 &
sleep 3
set -- $(sh /tmp/pidof.sh backend-i2c)
P1=$1
if [ -z "$P1" ]; then echo "T-07 no backend pid"; exit 1; fi
OUT0=$(/tmp/isendrecv -a 0x50 -n /dev/i2c0 -l 4 0xFE)
set -- $OUT0
C0=${5%h}
echo "T-07 counter before=$C0"
sh /tmp/faultforge.sh hang
/tmp/bench-client /dev/i2c0 -n 1 -m write -W 0x57 -o /tmp/t07.csv \
    >/tmp/t07-bench.log 2>&1
cat /tmp/t07-bench.log
set -- $(grep '^SUMMARY' /tmp/t07-bench.log)
ERR=${3#errors=}
MAXNS=${7#max=}
if [ "$ERR" != 1 ]; then echo "T-07 write did not fail"; FAIL=1; fi
if [ -z "$MAXNS" ] || [ "$MAXNS" -gt "$BUDGET_NS" ]; then
    echo "T-07 bound violated"; FAIL=1
fi
TRIES=0
P2=""
while [ $TRIES -lt 100 ]; do
    set -- $(sh /tmp/pidof.sh backend-i2c)
    if [ -n "$1" ] && [ "$1" != "$P1" ]; then P2=$1; break; fi
    TRIES=$((TRIES+1))
    sleep 0.1 2>/dev/null || sleep 1
done
if [ -z "$P2" ]; then echo "T-07 no respawn"; FAIL=1; fi
sleep 1
OUT1=$(/tmp/isendrecv -a 0x50 -n /dev/i2c0 -l 4 0xFE)
set -- $OUT1
C1=${5%h}
echo "T-07 counter after=$C1"
if [ -z "$C0" ] || [ -z "$C1" ]; then
    echo "T-07 counter unreadable"; FAIL=1
else
    D=$((0x$C1 - 0x$C0))
    echo "T-07 counter delta=$D"
    if [ "$D" -gt 1 ]; then echo "T-07 write replayed!"; FAIL=1; fi
fi
OUTR=$(/tmp/isendrecv -a 0x50 -n /dev/i2c0 -l 1 0x20)
echo "$OUTR"
if echo "$OUTR" | grep -q '57h'; then
    echo "T-07 stale value rewritten!"; FAIL=1
fi
sh /tmp/cleanup.sh >/dev/null 2>&1
if [ $FAIL -eq 0 ]; then echo T-07-PASS; else echo T-07-FAIL; fi
exit $FAIL
