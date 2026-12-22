#!/bin/sh
set -eu
app=$1
reader=$2
mode=$3
dir=$(mktemp -d)
trap 'rm -rf "$dir"' EXIT
"$app" "$mode" "$dir/feed" > "$dir/summary"
cat "$dir/summary"
grep -q "verified=32 batches=4 lots=336" "$dir/summary"
if "$app" "$mode" "$dir/feed" 2>/dev/null; then exit 1; fi
"$reader" replay "$dir/feed" > "$dir/rows"
awk -F, 'NF!=4 || $1!=NR || $2!=1 || $3!=10000+(NR-1)%3 || $4!=10+(NR-1)%2 {exit 1}
END {if (NR!=32) exit 1}' "$dir/rows"
