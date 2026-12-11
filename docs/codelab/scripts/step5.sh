#!/bin/sh
# Codelab step 5: tiny supervisor bounds the hung server by killing
# and respawning it; the blocked client is released, next call works.
# Prints STEP5-DONE.
slay -9 cl_hung_rm 2>/dev/null
slay -9 cl_rescue 2>/dev/null
sleep 1
slay -9 cl_rm_tmo 2>/dev/null
sleep 1
/tmp/cl_rescue /tmp/cl_hung_rm /tmp/cl_rm_tmo /dev/codelab/rescue 1000
slay -9 cl_hung_rm 2>/dev/null
slay -9 cl_rm_tmo 2>/dev/null
echo STEP5-DONE
