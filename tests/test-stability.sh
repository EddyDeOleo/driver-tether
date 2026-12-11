#!/bin/sh
# STABILITY: 50 alternating hang/kill cycles, each followed by trigger
# traffic. Requires: backend/proxy process counts unchanged (no leaks,
# no zombies), proxy fd count unchanged, still serving at the end.
# Prints STABILITY-PASS or STABILITY-FAIL.
FAIL=0
sh /tmp/cleanup.sh >/dev/null 2>&1
/tmp/tether-i2c --public /dev/i2c0 --backend-u 1 \
    --backend-path /tmp/backend-i2c --attempt-ms 100 --deadline-ms 500 \
    --policy failfast --init "0x10=0xAA" </dev/null >/tmp/st-px.log 2>&1 &
sleep 3
P0B=$(sh /tmp/pidof.sh backend-i2c | wc -l)
P0P=$(sh /tmp/pidof.sh tether-i2c | wc -l)
F0=$(pidin -f ao -p tether-i2c 2>/dev/null | wc -l)
echo "STABILITY before backend=$P0B proxy=$P0P fds=$F0"
i=1
while [ $i -le 50 ]; do
    if [ $((i % 2)) -eq 1 ]; then
        sh /tmp/faultforge.sh hang >/dev/null 2>&1
    else
        sh /tmp/faultforge.sh kill >/dev/null 2>&1
    fi
    OUT=$(/tmp/isendrecv -a 0x50 -n /dev/i2c0 -l 1 0x10 2>&1)
    if ! echo "$OUT" | grep -q 'Data recvd:'; then
        sleep 1
        OUT=$(/tmp/isendrecv -a 0x50 -n /dev/i2c0 -l 1 0x10 2>&1)
        if ! echo "$OUT" | grep -q 'Data recvd:'; then
            echo "STABILITY cycle $i not serving"; FAIL=1
        fi
    fi
    i=$((i+1))
done
P1B=$(sh /tmp/pidof.sh backend-i2c | wc -l)
P1P=$(sh /tmp/pidof.sh tether-i2c | wc -l)
F1=$(pidin -f ao -p tether-i2c 2>/dev/null | wc -l)
echo "STABILITY after backend=$P1B proxy=$P1P fds=$F1"
if [ "$P1B" != "$P0B" ] || [ "$P1P" != "$P0P" ]; then
    echo "STABILITY process leak"; FAIL=1
fi
if [ "$F1" != "$F0" ]; then echo "STABILITY fd leak"; FAIL=1; fi
/tmp/bench-client /dev/i2c0 -n 20 -r 100 -o /tmp/st.csv \
    >/tmp/st-bench.log 2>&1
set -- $(grep '^SUMMARY' /tmp/st-bench.log)
if [ "${3#errors=}" != 0 ]; then echo "STABILITY tail errors"; FAIL=1; fi
sh /tmp/cleanup.sh >/dev/null 2>&1
if [ $FAIL -eq 0 ]; then echo STABILITY-PASS; else echo STABILITY-FAIL; fi
exit $FAIL
