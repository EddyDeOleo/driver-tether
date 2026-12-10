#!/bin/sh
# S3 bisect: raw MsgSend forward vs libc devctl forward (both with timeout).
slay -9 s3_hungrm 2>/dev/null
slay -9 s3_proxy 2>/dev/null
slay -9 s3_rmclient 2>/dev/null
sleep 1
/tmp/s3_hungrm /dev/spike/s3hung HUNG </dev/null >/tmp/s3be.log 2>&1 &
sleep 2
/tmp/s3_proxy /dev/spike/s3proxy PROXY /dev/spike/s3hung </dev/null >/tmp/s3px.log 2>&1 &
sleep 2
cat /tmp/s3be.log
cat /tmp/s3px.log
(sleep 30; slay -9 s3_rmclient 2>/dev/null) </dev/null >/dev/null 2>&1 &
/tmp/s3_rmclient /dev/spike/s3proxy 2
echo "RMCLIENT_DONE rc=$?"
echo "=== proxy log:"; cat /tmp/s3px.log
echo "=== backend log:"; cat /tmp/s3be.log
echo "=== states:"; pidin 2>/dev/null | grep s3_
slay -9 s3_hungrm 2>/dev/null
slay -9 s3_proxy 2>/dev/null
slay -9 s3_rmclient 2>/dev/null
echo DONE-BISECT
