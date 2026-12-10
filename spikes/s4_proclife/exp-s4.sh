#!/bin/sh
# S4 experiment: kill / stop / respawn phases + leak check via pidin.
slay -9 s4_supervisor 2>/dev/null
slay -9 s4_child 2>/dev/null
sleep 1
pidin 2>/dev/null > /tmp/pidin-before.txt
echo "=== procs before:"; grep -c . /tmp/pidin-before.txt
echo "=== phase kill ==="
/tmp/s4_supervisor /tmp/s4_child kill
echo "=== phase stop ==="
/tmp/s4_supervisor /tmp/s4_child stop
echo "=== phase respawn x100 ==="
/tmp/s4_supervisor /tmp/s4_child respawn 100
echo "=== leak check ==="
sleep 1
pidin 2>/dev/null > /tmp/pidin-after.txt
echo "procs before/after:"; grep -c . /tmp/pidin-before.txt; grep -c . /tmp/pidin-after.txt
echo "s4_child leftovers:"; grep -c s4_child /tmp/pidin-after.txt
echo "defunct/zombie lines:"; grep -ci 'defunct\|zombie' /tmp/pidin-after.txt
echo DONE-S4
