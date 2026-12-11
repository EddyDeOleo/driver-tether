#!/bin/sh
# Codelab step 3: a client blocked forever on a hung server.
# Bounded and safe: watch it for 3 s, then slay the SERVER; the client
# is released with ESRCH (rc=3). Note: slaying the blocked client
# itself does NOT work while its server is wedged - the kill pends on
# the unblock, so servers are always slain before clients here.
# Prints STEP3-DONE.
slay -9 cl_hung_rm 2>/dev/null
sleep 1
slay -9 cl_rm_tmo 2>/dev/null
sleep 1
/tmp/cl_hung_rm /dev/codelab/hung </dev/null >/tmp/cl-step3-rm.log 2>&1 &
sleep 2
cat /tmp/cl-step3-rm.log
echo "ping (instant):"
/tmp/cl_rm_tmo /dev/codelab/hung ping 2000
echo "hang call in background (no timer, would block forever):"
/tmp/cl_rm_tmo /dev/codelab/hung hang 0 </dev/null >/tmp/cl-step3-cli.log 2>&1 &
CLIPID=$!
sleep 3
echo "--- client state after 3 s (REPLY = blocked on the server):"
pidin 2>/dev/null | grep cl_rm_tmo | grep -v grep
echo "--- killing the SERVER releases the client with ESRCH:"
slay -9 cl_hung_rm 2>/dev/null
wait $CLIPID 2>/dev/null
cat /tmp/cl-step3-cli.log
echo STEP3-DONE
