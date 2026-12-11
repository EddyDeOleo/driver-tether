#!/bin/sh
# T-01: 100Hz reads through the proxy for 10s (1000 calls) with zero
# errors; read data via the proxy identical to direct reads of the same
# backend. Data probes are read-only (1-byte address phase + recv), so
# they cannot mutate state on either path.
# Prints T-01-PASS or T-01-FAIL.
FAIL=0
sh /tmp/cleanup.sh >/dev/null 2>&1
rm -f /tmp/t01.csv /tmp/t01-bench.log
/tmp/tether-i2c --public /dev/i2c0 --backend-u 1 \
    --backend-path /tmp/backend-i2c --attempt-ms 100 --deadline-ms 500 \
    --policy failfast --init "0x10=0xAA,0x11=0xBB,0x20=0xCC" \
    </dev/null >/tmp/t01-px.log 2>&1 &
sleep 3
/tmp/bench-client /dev/i2c0 -n 1000 -r 100 -o /tmp/t01.csv \
    >/tmp/t01-bench.log 2>&1
cat /tmp/t01-bench.log
set -- $(grep '^SUMMARY' /tmp/t01-bench.log)
ERR=${3#errors=}
if [ "$ERR" != 0 ]; then echo "T-01 errors visible"; FAIL=1; fi
for A in 0x10 0x11 0x20 0x00 0xFE; do
    D=$(/tmp/isendrecv -a 0x50 -n /dev/i2c1 -l 2 $A)
    P=$(/tmp/isendrecv -a 0x50 -n /dev/i2c0 -l 2 $A)
    if [ "$D" != "$P" ]; then echo "T-01 data differs at $A"; FAIL=1; fi
done
C=$(/tmp/isendrecv -a 0x50 -n /dev/i2c0 -l 4 0xFE)
echo "$C"
echo "$C" | grep -q 'Data recvd: 3h 0h 0h 0h' || FAIL=1
sh /tmp/cleanup.sh >/dev/null 2>&1
if [ $FAIL -eq 0 ]; then echo T-01-PASS; else echo T-01-FAIL; fi
exit $FAIL
