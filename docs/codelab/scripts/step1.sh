#!/bin/sh
# Codelab step 1: one minimal RM + one client. Prints STEP1-DONE.
slay -9 cl_mini_rm 2>/dev/null
sleep 1
/tmp/cl_mini_rm /dev/codelab/mini FIRST </dev/null >/tmp/cl-step1-rm.log 2>&1 &
sleep 2
cat /tmp/cl-step1-rm.log
/tmp/cl_mini_client /dev/codelab/mini
slay -9 cl_mini_rm 2>/dev/null
echo STEP1-DONE
