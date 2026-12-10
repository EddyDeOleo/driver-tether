#!/bin/sh
# S5: 6 concurrent 10s-HANGs + 1 PING against a max-4 pool.
slay -9 s5_pool 2>/dev/null
slay -9 s5_client 2>/dev/null
sleep 1
/tmp/s5_pool /dev/spike/s5pool </dev/null >/tmp/s5.log 2>&1 &
sleep 2
cat /tmp/s5.log
echo "=== baseline PING (idle pool) ==="
/tmp/s5_client /dev/spike/s5pool ping
echo "=== launch 6 background HANGs ==="
/tmp/s5_client /dev/spike/s5pool hang </dev/null >/tmp/h0.out 2>&1 &
/tmp/s5_client /dev/spike/s5pool hang </dev/null >/tmp/h1.out 2>&1 &
/tmp/s5_client /dev/spike/s5pool hang </dev/null >/tmp/h2.out 2>&1 &
/tmp/s5_client /dev/spike/s5pool hang </dev/null >/tmp/h3.out 2>&1 &
/tmp/s5_client /dev/spike/s5pool hang </dev/null >/tmp/h4.out 2>&1 &
/tmp/s5_client /dev/spike/s5pool hang </dev/null >/tmp/h5.out 2>&1 &
sleep 2
echo "=== PING while pool saturated (expect ~8s if max=4 exhausts) ==="
/tmp/s5_client /dev/spike/s5pool ping
echo "=== wait for HANGs, show waves ==="
sleep 25
cat /tmp/h0.out /tmp/h1.out /tmp/h2.out /tmp/h3.out /tmp/h4.out /tmp/h5.out
echo "=== server HANG start/done count:"
grep -c 'HANG start' /tmp/s5.log
grep -c 'HANG done' /tmp/s5.log
slay -9 s5_pool 2>/dev/null
slay -9 s5_client 2>/dev/null
echo DONE-S5
