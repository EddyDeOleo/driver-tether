#!/bin/sh
# faultforge.sh - fault injection for DriverTether (runs in the guest).
# Usage: faultforge.sh hang|kill|status [name]
# Finds the backend PID via pidin (no pgrep on the guest). Signals use
# verified slay syntax: -h holds (SIGSTOP), -9 kills, -u releases.
NAME=${2:-backend-i2c}
pids()
{
    pidin -p "$NAME" 2>/dev/null | while read pid tid name rest; do
        case "$pid" in
        ''|*[!0-9]*) continue;;
        *) echo "$pid";;
        esac
    done
}
case "$1" in
hang)
    P=$(pids)
    if [ -z "$P" ]; then echo "faultforge: no $NAME running"; exit 1; fi
    # shellcheck disable=SC2086
    slay -h $P && echo "faultforge: held $P"
    ;;
kill)
    P=$(pids)
    if [ -z "$P" ]; then echo "faultforge: no $NAME running"; exit 1; fi
    # shellcheck disable=SC2086
    slay -9 $P && echo "faultforge: killed $P"
    ;;
status)
    P=$(pids)
    if [ -n "$P" ]; then
        echo "faultforge: $NAME alive: $P"
    else
        echo "faultforge: $NAME not running"
    fi
    ;;
*)
    echo "usage: faultforge.sh hang|kill|status [name]"
    exit 2
    ;;
esac
