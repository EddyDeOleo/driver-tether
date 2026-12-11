#!/bin/sh
# A1: full DCMD_I2C_SENDRECV round trip WITH returned data through the proxy.
# Oracle: same client, same seed, direct vs proxy outputs must be identical
# (backend restarted between phases for identical initial state). Also the
# SDK isend/isendrecv utilities through both paths.
# Prints A1-PASS or A1-FAIL. No step can hang (all servers healthy here).
TDIR=/tmp/a1
rm -rf $TDIR
mkdir -p $TDIR
slay -9 backend-i2c 2>/dev/null
slay -9 tether-i2c 2>/dev/null
slay -9 a1_client 2>/dev/null
sleep 1
echo "--- phase 1: direct backend"
/tmp/backend-i2c --u 1 </dev/null >/tmp/a1-be.log 2>&1 &
sleep 2
/tmp/a1_client /dev/i2c1 7 > $TDIR/direct.out 2>&1
/tmp/isendrecv -a 0x50 -n /dev/i2c1 -l 4 0xDE 0xAD > $TDIR/direct-util.out 2>&1
/tmp/isend -a 0x50 -n /dev/i2c1 0x01 0x02 >> $TDIR/direct-util.out 2>&1
slay -9 backend-i2c 2>/dev/null
sleep 1
echo "--- phase 2: through proxy (fresh backend)"
/tmp/backend-i2c --u 1 </dev/null >/tmp/a1-be.log 2>&1 &
sleep 2
/tmp/tether-i2c --public /dev/i2c0 --backend-u 1 </dev/null >/tmp/a1-px.log 2>&1 &
sleep 2
cat /tmp/a1-px.log
/tmp/a1_client /dev/i2c0 7 > $TDIR/proxy.out 2>&1
/tmp/isendrecv -a 0x50 -n /dev/i2c0 -l 4 0xDE 0xAD > $TDIR/proxy-util.out 2>&1
/tmp/isend -a 0x50 -n /dev/i2c0 0x01 0x02 >> $TDIR/proxy-util.out 2>&1
echo "--- diffs (path line normalized)"
grep -v '^path=' $TDIR/direct.out > $TDIR/direct.cmp
grep -v '^path=' $TDIR/proxy.out > $TDIR/proxy.cmp
FAIL=0
diff $TDIR/direct.cmp $TDIR/proxy.cmp || FAIL=1
diff $TDIR/direct-util.out $TDIR/proxy-util.out || FAIL=1
slay -9 backend-i2c 2>/dev/null
slay -9 tether-i2c 2>/dev/null
slay -9 a1_client 2>/dev/null
if [ $FAIL -eq 0 ]; then echo A1-PASS; else echo A1-FAIL; fi
exit $FAIL
