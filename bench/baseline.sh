#!/bin/sh
# T3 baseline: direct client against a lone backend, backend held 8 s.
# Shows the client blocking for the full hold with nothing recovering it.
# Prints BASELINE-DONE. CSV stays in /tmp for scp.
sh /tmp/cleanup.sh >/dev/null 2>&1
rm -f /tmp/baseline.csv /tmp/baseline-bench.log
/tmp/backend-i2c --u 1 </dev/null >/tmp/baseline-be.log 2>&1 &
sleep 2
P1=$(sh /tmp/pidof.sh backend-i2c)
if [ -z "$P1" ]; then echo "BASELINE no backend"; exit 1; fi
echo "BASELINE backend pid=$P1, starting direct traffic"
/tmp/bench-client /dev/i2c1 -n 1500 -r 100 -o /tmp/baseline.csv \
    >/tmp/baseline-bench.log 2>&1 &
BENCH=$!
sleep 2
slay -h "$P1" && echo "BASELINE held $P1"
sleep 8
slay -u "$P1" && echo "BASELINE released $P1"
wait "$BENCH"
S=$(grep '^SUMMARY' /tmp/baseline-bench.log)
echo "BASELINE $S"
P2=$(sh /tmp/pidof.sh backend-i2c)
echo "BASELINE backend pid now=$P2 (same process, nothing restarted it)"
echo "BASELINE rows over 1s (the blocked call):"
grep -E ',[0-9]{10},' /tmp/baseline.csv | head -3
sh /tmp/cleanup.sh >/dev/null 2>&1
echo BASELINE-DONE
