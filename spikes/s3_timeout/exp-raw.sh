#!/bin/sh
# S3 raw-path experiment: hung server + timing client, then server kill.
slay -9 s3_hung 2>/dev/null
sleep 1
rm -f /tmp/s3hung.info /tmp/s3hung.log
/tmp/s3_hung </dev/null >/tmp/s3hung.out 2>&1 &
sleep 2
cat /tmp/s3hung.out
(sleep 45; slay -9 s3_client 2>/dev/null) </dev/null >/dev/null 2>&1 &
/tmp/s3_client /tmp/s3hung.info 60 200
echo "CLIENT_DONE rc=$?"
echo "=== server log tail + received count (expect 60 + ghost):"
cat /tmp/s3hung.log
grep -c '^got #' /tmp/s3hung.log
grep -c 'pulse' /tmp/s3hung.log
echo "=== server still alive:"
pidin 2>/dev/null | grep s3_hung
echo "=== kill server, client with fresh connect:"
slay -9 s3_hung 2>/dev/null
sleep 1
/tmp/s3_client /tmp/s3hung.info 3 200
echo DONE-RAW
