#!/bin/sh
# S3 T1: server-thread timeout to RAW channel. Client runs detached; the
# host peeks at /tmp/t1.out afterwards (nothing here can hang ssh).
slay -9 s3_hung 2>/dev/null
slay -9 s3_hungrm 2>/dev/null
slay -9 s3_proxy 2>/dev/null
slay -9 s3_t1 2>/dev/null
sleep 1
rm -f /tmp/s3hung.info /tmp/s3hung.log
/tmp/s3_hung </dev/null >/tmp/s3hung.out 2>&1 &
sleep 1
/tmp/s3_hungrm /dev/spike/s3hung HUNG </dev/null >/tmp/s3be.log 2>&1 &
sleep 2
/tmp/s3_proxy /dev/spike/s3proxy PROXY /dev/spike/s3hung </dev/null >/tmp/s3px.log 2>&1 &
sleep 2
cat /tmp/s3hung.out
cat /tmp/s3be.log
cat /tmp/s3px.log
rm -f /tmp/t1.out
/tmp/s3_t1 /dev/spike/s3proxy </dev/null >/tmp/t1.out 2>&1 &
echo T1LAUNCHED
