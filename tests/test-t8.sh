#!/bin/sh
# T8: tetherctl report pretty-prints a real incident log (one hang).
# Also checks --help (exit 0) and missing-file (exit 1).
# Prints T8-PASS or T8-FAIL. Standalone (not in run_all.sh).
FAIL=0
sh /tmp/cleanup.sh >/dev/null 2>&1
rm -f /tmp/t8.log /tmp/t8.csv
/tmp/tether-i2c --public /dev/i2c0 --backend-u 1 \
    --backend-path /tmp/backend-i2c --attempt-ms 100 --deadline-ms 500 \
    --policy failfast --log /tmp/t8.log --init "0x10=0xAA" \
    </dev/null >/tmp/t8-px.log 2>&1 &
sleep 3
P=$(sh /tmp/pidof.sh backend-i2c | head -1)
/tmp/bench-client /dev/i2c0 -n 300 -r 100 -o /tmp/t8.csv \
    >/tmp/t8-bench.log 2>&1 &
BENCH=$!
sleep 1
slay -h "$P"
wait "$BENCH"
OUT=$(/tmp/tetherctl report /tmp/t8.log)
echo "$OUT"
echo "$OUT" | grep -q 'ATTEMPT_TIMEOUT' || FAIL=1
echo "$OUT" | grep -q '1 incident(s)' || FAIL=1
/tmp/tetherctl --help >/dev/null 2>&1 || FAIL=1
/tmp/tetherctl report /tmp/does-not-exist >/dev/null 2>&1 && FAIL=1
sh /tmp/cleanup.sh >/dev/null 2>&1
if [ $FAIL -eq 0 ]; then echo T8-PASS; else echo T8-FAIL; fi
exit $FAIL
