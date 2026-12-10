#!/bin/sh
# S3 UNBLOCK-flag isolation (see README 4c). Run in TWO host steps:
#   sh /tmp/exp-unblock.sh 0    -> completes (~1s, 3x ETIMEDOUT)
#   sh /tmp/exp-unblock.sh unblock -> HANGS BY DESIGN (no timeout delivery);
#                                    terminate the ssh host-side after ~30s.
# The hang IS the data (exp-unblock1.log is truncated at the hang point).
MODE=${1:-0}
slay -9 s3_hung2 2>/dev/null
sleep 1
rm -f /tmp/s3hung2.info
/tmp/s3_hung2 /tmp/s3hung2.info "$MODE" </dev/null >/tmp/hung2.out 2>&1 &
sleep 2
cat /tmp/hung2.out
/tmp/s3_client /tmp/s3hung2.info 3 200
echo PHASE_DONE
