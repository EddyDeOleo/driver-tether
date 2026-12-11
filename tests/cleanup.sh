#!/bin/sh
# Kill every DriverTether/spike process so the next test starts clean.
slay -9 stub-i2c 2>/dev/null
slay -9 backend-i2c 2>/dev/null
slay -9 tether-i2c 2>/dev/null
slay -9 a1_client 2>/dev/null
slay -9 bench-client 2>/dev/null
slay -9 s4_supervisor 2>/dev/null
slay -9 s4_child 2>/dev/null
sleep 1
echo CLEANED
