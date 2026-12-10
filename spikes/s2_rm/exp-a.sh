#!/bin/sh
# S2 experiment (a): two instances registering the SAME path.
cp /tmp/s2_rm /tmp/s2_rmA
cp /tmp/s2_rm /tmp/s2_rmB
chmod +x /tmp/s2_rmA /tmp/s2_rmB
slay -9 s2_rmA 2>/dev/null
slay -9 s2_rmB 2>/dev/null
slay -9 s2_rm 2>/dev/null
sleep 1
echo "=== A1: A alone (none) ==="
/tmp/s2_rmA /dev/spike/test AAA none </dev/null >/tmp/s2a.log 2>&1 &
sleep 2
cat /tmp/s2a.log
/tmp/s2_client /dev/spike/test
echo "=== A2: B same path (none) ==="
/tmp/s2_rmB /dev/spike/test BBB none </dev/null >/tmp/s2b.log 2>&1 &
sleep 2
cat /tmp/s2b.log
/tmp/s2_client /dev/spike/test
/tmp/s2_client /dev/spike/test
/tmp/s2_client /dev/spike/test
echo "=== A3: slay A only, who serves? ==="
slay -9 s2_rmA 2>/dev/null
sleep 1
/tmp/s2_client /dev/spike/test
echo "=== A4: fresh, B first then A ==="
slay -9 s2_rmB 2>/dev/null
sleep 1
/tmp/s2_rmB /dev/spike/test BBB none </dev/null >/tmp/s2b2.log 2>&1 &
sleep 2
/tmp/s2_rmA /dev/spike/test AAA none </dev/null >/tmp/s2a2.log 2>&1 &
sleep 2
cat /tmp/s2b2.log
cat /tmp/s2a2.log
/tmp/s2_client /dev/spike/test
/tmp/s2_client /dev/spike/test
slay -9 s2_rmA 2>/dev/null
slay -9 s2_rmB 2>/dev/null
echo DONE-A
