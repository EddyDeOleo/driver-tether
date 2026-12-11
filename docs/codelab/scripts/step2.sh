#!/bin/sh
# Codelab step 2: interposition. Last-wins by default, BEFORE wins
# regardless of order. Prints STEP2-DONE.
slay -9 cl_mini_rm 2>/dev/null
sleep 1
echo "=== A(OLD, none), then B(NEW, none): last registrant wins ==="
/tmp/cl_mini_rm /dev/codelab/mini OLD none </dev/null >/tmp/cl-s2a.log 2>&1 &
sleep 1
/tmp/cl_mini_client /dev/codelab/mini
/tmp/cl_mini_rm /dev/codelab/mini NEW none </dev/null >/tmp/cl-s2b.log 2>&1 &
sleep 1
/tmp/cl_mini_client /dev/codelab/mini
/tmp/cl_mini_client /dev/codelab/mini
slay -9 cl_mini_rm 2>/dev/null
sleep 1
echo "=== C(BASE, none), then D(FRONT, before): BEFORE wins ==="
/tmp/cl_mini_rm /dev/codelab/mini BASE none </dev/null >/tmp/cl-s2c.log 2>&1 &
sleep 1
/tmp/cl_mini_rm /dev/codelab/mini FRONT before </dev/null >/tmp/cl-s2d.log 2>&1 &
sleep 1
/tmp/cl_mini_client /dev/codelab/mini
/tmp/cl_mini_client /dev/codelab/mini
slay -9 cl_mini_rm 2>/dev/null
echo STEP2-DONE
