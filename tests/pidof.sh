#!/bin/sh
# pidof.sh NAME: print PIDs of processes named NAME (one per line).
# Portable over pidin (no pgrep/awk on the guest).
pidin -p "$1" 2>/dev/null | while read pid tid name rest; do
    case "$pid" in
    ''|*[!0-9]*) continue;;
    *) echo "$pid";;
    esac
done
