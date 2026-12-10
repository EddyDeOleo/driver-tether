#!/bin/sh
# S3 SEND-state probe: wedge the RM backend, then time a PING that is never
# received. FIRES@200ms (unreceived sends need no ack) or HANGS (ack needed)?
slay -9 s3_hungrm 2>/dev/null
slay -9 s3_rmtmo 2>/dev/null
sleep 1
/tmp/s3_hungrm /dev/spike/s3hung HUNG </dev/null >/tmp/s3be.log 2>&1 &
sleep 2
cat /tmp/s3be.log
echo "=== wedge backend with background HANG (60s timer, will pend-ack) ==="
/tmp/s3_rmtmo /dev/spike/s3hung hang 60000 </dev/null >/tmp/wedge.out 2>&1 &
sleep 2
cat /tmp/s3be.log
echo "=== SEND-state PING with 200ms timer (expect fire or hang) ==="
/tmp/s3_rmtmo /dev/spike/s3hung ping 200
echo "SEND_DONE rc=$?"
echo "=== wedge.out:"; cat /tmp/wedge.out
slay -9 s3_hungrm 2>/dev/null
slay -9 s3_rmtmo 2>/dev/null
echo DONE-SEND
