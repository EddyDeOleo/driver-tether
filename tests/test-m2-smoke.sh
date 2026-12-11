#!/bin/sh
# M2-SMOKE: backend-i2c register model, direct (no proxy).
# Writes regs, reads them back, checks the 0xFE write counter.
# Prints M2-SMOKE-PASS or M2-SMOKE-FAIL.
slay -9 backend-i2c 2>/dev/null
sleep 1
/tmp/backend-i2c --u 1 </dev/null >/tmp/m2-be.log 2>&1 &
sleep 2
FAIL=0
/tmp/isend -a 0x50 -n /dev/i2c1 0x10 0xAA 0xBB || FAIL=1
OUT=$(/tmp/isendrecv -a 0x50 -n /dev/i2c1 -l 2 0x10) || FAIL=1
echo "$OUT"
echo "$OUT" | grep -q 'aah bbh' || FAIL=1
OUT2=$(/tmp/isendrecv -a 0x50 -n /dev/i2c1 -l 4 0xFE) || FAIL=1
echo "$OUT2"
echo "$OUT2" | grep -q 'Data recvd: 1h 0h 0h 0h' || FAIL=1
/tmp/isendrecv -a 0x50 -n /dev/i2c1 -l 1 0x10 >/dev/null || FAIL=1
OUT3=$(/tmp/isendrecv -a 0x50 -n /dev/i2c1 -l 4 0xFE) || FAIL=1
echo "$OUT3"
echo "$OUT3" | grep -q 'Data recvd: 1h 0h 0h 0h' || FAIL=1
slay -9 backend-i2c 2>/dev/null
if [ $FAIL -eq 0 ]; then echo M2-SMOKE-PASS; else echo M2-SMOKE-FAIL; fi
exit $FAIL
