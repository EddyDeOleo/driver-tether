#!/bin/sh
# B1: interleaved direct-vs-proxy healthy latency, 3 rounds x 2000 calls.
# Direct path: manually started backend on /dev/i2c1. Proxy path: proxy
# on /dev/i2c0 with its own backend on /dev/i2c2. Both live at once;
# bench runs alternate back to back at 100 Hz. CSVs stay in /tmp for scp.
# Prints B1-DONE (SUMMARYs inline) or B1-FAIL.
FAIL=0
sh /tmp/cleanup.sh >/dev/null 2>&1
rm -f /tmp/b1-*.csv /tmp/b1-*.log
/tmp/backend-i2c --u 1 </dev/null >/tmp/b1-be.log 2>&1 &
sleep 2
/tmp/tether-i2c --public /dev/i2c0 --backend-u 2 \
    --backend-path /tmp/backend-i2c --attempt-ms 100 --deadline-ms 500 \
    --policy failfast --init "0x10=0xAA" </dev/null >/tmp/b1-px.log 2>&1 &
sleep 3
NB=$(sh /tmp/pidof.sh backend-i2c | wc -l)
if [ "$NB" != 2 ]; then echo "B1 backends=$NB, want 2"; exit 1; fi
for R in 1 2 3; do
    /tmp/bench-client /dev/i2c1 -n 2000 -r 100 -o /tmp/b1-direct-$R.csv \
        >/tmp/b1-direct-$R.log 2>&1
    S=$(grep '^SUMMARY' /tmp/b1-direct-$R.log)
    echo "B1 direct R$R: $S"
    /tmp/bench-client /dev/i2c0 -n 2000 -r 100 -o /tmp/b1-proxy-$R.csv \
        >/tmp/b1-proxy-$R.log 2>&1
    S=$(grep '^SUMMARY' /tmp/b1-proxy-$R.log)
    echo "B1 proxy R$R: $S"
done
/tmp/b1cycles /dev/i2c1 2000
/tmp/b1cycles /dev/i2c0 2000
sh /tmp/cleanup.sh >/dev/null 2>&1
echo B1-DONE
exit $FAIL
