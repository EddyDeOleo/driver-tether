#!/bin/sh
# DriverTether test runner (runs in the guest). Extend with more tests later.
# Each test_*.sh prints its own PASS/FAIL and cleans up after itself.
FAIL=0
sh /tmp/test-m2-smoke.sh || FAIL=1
sh /tmp/test-a1.sh || FAIL=1
sh /tmp/test-t03.sh || FAIL=1
sh /tmp/test-t04.sh || FAIL=1
sh /tmp/test-t05.sh || FAIL=1
sh /tmp/test-t06.sh || FAIL=1
sh /tmp/test-t07.sh || FAIL=1
sh /tmp/test-t01.sh || FAIL=1
sh /tmp/test-t11.sh || FAIL=1
sh /tmp/test-t14.sh || FAIL=1
sh /tmp/test-stability.sh || FAIL=1
sh /tmp/cleanup.sh
if [ $FAIL -eq 0 ]; then echo RUN_ALL-PASS; else echo RUN_ALL-FAIL; fi
exit $FAIL
