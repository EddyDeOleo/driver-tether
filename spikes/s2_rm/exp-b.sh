#!/bin/sh
# S2 experiment (b): do _RESMGR_FLAG_BEFORE/_RESMGR_FLAG_AFTER let a later
# process take precedence (or an earlier one keep it)?
case1() {
    # $1=A flags $2=B flags $3=title
    slay -9 s2_rmA 2>/dev/null
    slay -9 s2_rmB 2>/dev/null
    sleep 1
    echo "=== $3 ==="
    /tmp/s2_rmA /dev/spike/test AAA "$1" </dev/null >/tmp/s2a.log 2>&1 &
    sleep 2
    /tmp/s2_rmB /dev/spike/test BBB "$2" </dev/null >/tmp/s2b.log 2>&1 &
    sleep 2
    cat /tmp/s2a.log
    cat /tmp/s2b.log
    /tmp/s2_client /dev/spike/test
    /tmp/s2_client /dev/spike/test
}
case1 none before "B1: A(none) first, B(before) second"
case1 before none "B2: A(before) first, B(none) second"
case1 none after "B3: A(none) first, B(after) second"
case1 after none "B4: A(after) first, B(none) second"
case1 before before "B5: A(before) first, B(before) second"
case1 after after "B6: A(after) first, B(after) second"
slay -9 s2_rmA 2>/dev/null
slay -9 s2_rmB 2>/dev/null
echo DONE-B
