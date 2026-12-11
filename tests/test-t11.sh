#!/bin/sh
# T-11: malformed devctls are rejected (rc != 0), the proxy stays alive
# (same pid, serves valid calls), and no incident is logged (client bugs
# are not backend faults).
# Prints T-11-PASS or T-11-FAIL.
FAIL=0
sh /tmp/cleanup.sh >/dev/null 2>&1
rm -f /tmp/t11.out /tmp/t11-incidents.log
/tmp/tether-i2c --public /dev/i2c0 --backend-u 1 \
    --backend-path /tmp/backend-i2c --attempt-ms 100 --deadline-ms 500 \
    --log /tmp/t11-incidents.log </dev/null >/tmp/t11-px.log 2>&1 &
sleep 3
set -- $(sh /tmp/pidof.sh tether-i2c)
PXPID=$1
/tmp/t11_client /dev/i2c0 > /tmp/t11.out 2>&1
cat /tmp/t11.out
NOK=$(grep -c 'rc=0$' /tmp/t11.out)
if [ "$NOK" != 0 ]; then echo "T-11 accepted bad input"; FAIL=1; fi
NCASES=$(grep -c '^T11 case=' /tmp/t11.out)
if [ "$NCASES" != 10 ]; then echo "T-11 ran $NCASES/10"; FAIL=1; fi
set -- $(sh /tmp/pidof.sh tether-i2c)
if [ "$1" != "$PXPID" ]; then echo "T-11 proxy died"; FAIL=1; fi
OUT=$(/tmp/isendrecv -a 0x50 -n /dev/i2c0 -l 2 0x00)
echo "$OUT"
echo "$OUT" | grep -q 'Data recvd:' || FAIL=1
NINC=$(grep -c '^seq=' /tmp/t11-incidents.log)
if [ "$NINC" != 0 ]; then echo "T-11 logged $NINC"; FAIL=1; fi
sh /tmp/cleanup.sh >/dev/null 2>&1
if [ $FAIL -eq 0 ]; then echo T-11-PASS; else echo T-11-FAIL; fi
exit $FAIL
