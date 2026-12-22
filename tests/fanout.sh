#!/bin/sh
set -eu
app=$1
mode=$2
check() {
    result=$("$app" "$1" "$mode")
    printf '%s\n' "$result"
    test "$(printf '%s\n' "$result" | grep -c "$2")" -eq "$3"
}
check lossless 'offered=10000 received=10000 dropped=0 gaps=0 missing=0 status=0' 3
check drop 'reader=0 offered=10000 received=2 dropped=9998 gaps=9998 missing=0 status=0' 1
check burst 'offered=256 received=256 dropped=0 gaps=0 missing=0 status=0' 3
check idle 'offered=0 received=0' 3
check interrupt 'offered=64 received=64 dropped=0 gaps=0 missing=0 status=0' 3
check recover 'offered=10000 received=10000 dropped=0 gaps=0 missing=0 status=0' 3
printf '%s\n' "$result" | grep 'reader=0 offered=3 received=0 dropped=0 gaps=0 missing=3 status=137'
