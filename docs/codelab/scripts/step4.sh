#!/bin/sh
# Codelab step 4: the same TimerTimeout works on a raw channel but does
# NOT release a client blocked on a resource-manager server.
# Prints STEP4-DONE.
slay -9 cl_hung_srv 2>/dev/null
slay -9 cl_hung_rm 2>/dev/null
sleep 1
slay -9 cl_timeout_client 2>/dev/null
slay -9 cl_rm_tmo 2>/dev/null
sleep 1
echo "=== 4a: raw channel + TimerTimeout (works) ==="
rm -f /tmp/cl-hung.info
/tmp/cl_hung_srv /tmp/cl-hung.info </dev/null >/tmp/cl-step4-srv.log 2>&1 &
sleep 1
cat /tmp/cl-step4-srv.log
/tmp/cl_timeout_client /tmp/cl-hung.info 10 200
slay -9 cl_hung_srv 2>/dev/null
sleep 1
echo "=== 4b: same timer vs hung RM (does NOT fire) ==="
/tmp/cl_hung_rm /dev/codelab/hung </dev/null >/tmp/cl-step4-rm.log 2>&1 &
sleep 2
/tmp/cl_rm_tmo /dev/codelab/hung hang 200 </dev/null >/tmp/cl-step4-cli.log 2>&1 &
CLIPID=$!
sleep 3
echo "--- 3 s later (15x past D=200 ms): client still blocked:"
pidin 2>/dev/null | grep cl_rm_tmo | grep -v grep
echo "--- client log so far (timer line only, no result):"
cat /tmp/cl-step4-cli.log
echo "--- killing the SERVER releases it:"
slay -9 cl_hung_rm 2>/dev/null
wait $CLIPID 2>/dev/null
sleep 1
cat /tmp/cl-step4-cli.log
slay -9 cl_rm_tmo 2>/dev/null
echo STEP4-DONE
