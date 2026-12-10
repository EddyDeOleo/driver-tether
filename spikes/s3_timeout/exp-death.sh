#!/bin/sh
# S3 death-unblocks test: stuck proxy forward + SIGKILL the backend.
# Prediction: proxy's devctl fails fast (ESRCH-ish), proxy replies, the
# waiting client completes; proxy's next forward fails fast too.
slay -9 s3_hungrm 2>/dev/null
slay -9 s3_proxy 2>/dev/null
slay -9 s3_rmtmo 2>/dev/null
sleep 1
/tmp/s3_hungrm /dev/spike/s3hung HUNG </dev/null >/tmp/s3be.log 2>&1 &
sleep 2
/tmp/s3_proxy /dev/spike/s3proxy PROXY /dev/spike/s3hung </dev/null >/tmp/s3px.log 2>&1 &
sleep 2
cat /tmp/s3be.log
cat /tmp/s3px.log
echo "=== background FWD (will stick), then slay backend ==="
rm -f /tmp/death.out
/tmp/s3_rmtmo /dev/spike/s3proxy fwd 60000 </dev/null >/tmp/death.out 2>&1 &
sleep 3
echo "--- states while stuck:"
pidin 2>/dev/null | grep -E "s3_proxy|s3_hungrm|s3_rmtmo"
slay -9 s3_hungrm 2>/dev/null
sleep 2
echo "--- background client output after backend death:"
cat /tmp/death.out
echo "--- proxy log:"; cat /tmp/s3px.log
echo "--- proxy next forward (fast fail?):"
/tmp/s3_rmtmo /dev/spike/s3proxy fwd 5000
echo "--- proxy IDENT (alive?):"
/tmp/s3_rmtmo /dev/spike/s3proxy ping 2000
slay -9 s3_proxy 2>/dev/null
slay -9 s3_rmtmo 2>/dev/null
echo DONE-DEATH
