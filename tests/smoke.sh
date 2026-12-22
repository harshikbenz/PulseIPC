#!/bin/sh
set -eu
demo=${1:-./build/pulse_demo}
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
cat > "$tmp/expected" <<'CSV'
seq,symbol,price_ticks,qty
1,DEMO,10000,10
2,DEMO,10001,11
3,DEMO,10002,10
4,DEMO,10000,11
5,DEMO,10001,10
CSV
"$demo" > "$tmp/default"
"$demo" 5 > "$tmp/five"
diff -u "$tmp/expected" "$tmp/default"
diff -u "$tmp/expected" "$tmp/five"
"$demo" 1 > "$tmp/one"
head -n 2 "$tmp/expected" > "$tmp/first"
diff -u "$tmp/first" "$tmp/one"
# The largest supported run must end on the right event.
"$demo" 1000000 > "$tmp/large"
test "$(wc -l < "$tmp/large")" -eq 1000001
test "$(tail -n 1 "$tmp/large")" = "1000000,DEMO,10000,11"

# A full device simulates a write failure on Linux.
if test -c /dev/full; then
  status=0
  "$demo" 5 > /dev/full 2> "$tmp/error" || status=$?
  test "$status" -eq 1
  test -s "$tmp/error"
fi

reject() {
  status=0
  "$demo" "$@" > "$tmp/out" 2> "$tmp/error" || status=$?
  test "$status" -eq 2 && test ! -s "$tmp/out" && test -s "$tmp/error" || exit 1
}
for bad in 0 -1 2.5 1x '' 1000001 999999999999; do reject "$bad"; done
reject 1 2
echo "PASS: deterministic feed and input validation"
