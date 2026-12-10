#!/bin/sh
# S3 RM-path experiment: hung backend RM + proxy RM + measuring client,
# then SIGKILL the backend and observe clean failures.
slay -9 s3_hungrm 2>/dev/null
slay -9 s3_proxy 2>/dev/null
slay -9 s3_rmclient 2>/dev/null
sleep 1
echo "=== start backend, then proxy ==="
/tmp/s3_hungrm /dev/spike/s3hung HUNG </dev/null >/tmp/s3be.log 2>&1 &
sleep 2
cat /tmp/s3be.log
/tmp/s3_proxy /dev/spike/s3proxy PROXY /dev/spike/s3hung </dev/null >/tmp/s3px.log 2>&1 &
sleep 2
cat /tmp/s3px.log
echo "=== RM client: IDENT + 10 FWD + IDENT + 3 PINGFWD ==="
(sleep 60; slay -9 s3_rmclient 2>/dev/null) </dev/null >/dev/null 2>&1 &
/tmp/s3_rmclient /dev/spike/s3proxy 10
echo "RMCLIENT_DONE rc=$?"
echo "=== proxy log:"; cat /tmp/s3px.log
echo "=== backend log:"; cat /tmp/s3be.log
echo "=== SIGKILL backend, then client again ==="
slay -9 s3_hungrm 2>/dev/null
sleep 1
pidin 2>/dev/null | grep s3_
(sleep 30; slay -9 s3_rmclient 2>/dev/null) </dev/null >/dev/null 2>&1 &
/tmp/s3_rmclient /dev/spike/s3proxy 3
echo "RMCLIENT2_DONE rc=$?"
echo "=== proxy still alive + serving IDENT:"
pidin 2>/dev/null | grep s3_proxy
slay -9 s3_proxy 2>/dev/null
sleep 1
ls /dev/spike/ 2>&1
echo DONE-RM
