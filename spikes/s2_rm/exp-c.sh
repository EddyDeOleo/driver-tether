#!/bin/sh
# S2 experiment (c): stub backend under private name + proxy on public name,
# then TRUE shadowing of the stub's own name.
slay -9 stub-i2c 2>/dev/null
slay -9 s2_rm 2>/dev/null
slay -9 s2_rmA 2>/dev/null
slay -9 s2_rmB 2>/dev/null
sleep 1
ls /tmp/stub-i2c /tmp/isend /tmp/isendrecv /tmp/s1_client-i2c 2>&1
echo "=== C1: stub private /dev/i2c9, proxy fresh on /dev/i2c0 ==="
/tmp/stub-i2c --u 9 </dev/null >/tmp/stub.log 2>&1 &
sleep 2
ls /dev/i2c9
/tmp/s2_rm /dev/i2c0 PROXY none </dev/null >/tmp/s2c.log 2>&1 &
sleep 2
cat /tmp/s2c.log
echo "--- public name reaches proxy:"
/tmp/s2_client /dev/i2c0
echo "--- backend still reachable directly:"
/tmp/isendrecv -a 0x50 -n /dev/i2c9 -l 4 0xDE 0xAD; echo "ISENDRECV_EXIT:$?"
echo "--- real I2C client on PUBLIC name (proxy speaks no I2C):"
/tmp/isend -a 0x50 -n /dev/i2c0 0x01; echo "ISEND_EXIT:$?"
echo "=== C2: stub FIRST on /dev/i2c0, proxy BEFORE shadows it ==="
slay -9 stub-i2c 2>/dev/null
slay -9 s2_rm 2>/dev/null
sleep 1
/tmp/stub-i2c --u 0 </dev/null >/tmp/stub.log 2>&1 &
sleep 2
echo "--- baseline: isend on stub-owned /dev/i2c0:"
/tmp/isend -a 0x50 -n /dev/i2c0 0x01; echo "ISEND_EXIT:$?"
/tmp/s2_rm /dev/i2c0 PROXY before </dev/null >/tmp/s2c.log 2>&1 &
sleep 2
cat /tmp/s2c.log
echo "--- after proxy: s2_client:"
/tmp/s2_client /dev/i2c0
echo "--- after proxy: isend:"
/tmp/isend -a 0x50 -n /dev/i2c0 0x01; echo "ISEND_EXIT:$?"
echo "--- kill proxy: stub serves again?"
slay -9 s2_rm 2>/dev/null
sleep 1
/tmp/isend -a 0x50 -n /dev/i2c0 0x01; echo "ISEND_EXIT:$?"
echo "=== C3: stub FIRST on /dev/i2c0, proxy NONE second ==="
/tmp/s2_rm /dev/i2c0 PROXY none </dev/null >/tmp/s2c.log 2>&1 &
sleep 2
cat /tmp/s2c.log
/tmp/s2_client /dev/i2c0
/tmp/isend -a 0x50 -n /dev/i2c0 0x01; echo "ISEND_EXIT:$?"
slay -9 stub-i2c 2>/dev/null
slay -9 s2_rm 2>/dev/null
sleep 1
ls /dev/i2c* 2>&1
echo DONE-C
