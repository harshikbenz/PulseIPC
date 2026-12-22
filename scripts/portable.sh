#!/bin/sh
# Build the portable examples with just a C++20 compiler, a shell and POSIX tools.
set -eu
cd "$(dirname "$0")/.."
dir=build-portable
mkdir -p "$dir"
compile() {
    "${CXX:-c++}" -std=c++20 -Wall -Wextra -Wpedantic -O2 -Iinclude -pthread "$@"
}
objects=""
for unit in codec process region stream; do
    compile -c "src/$unit.cpp" -o "$dir/$unit.o"
    objects="$objects $dir/$unit.o"
done

for path in apps/pulse_demo apps/supervisor apps/fanout tests/streams tests/queues benchmarks/layout benchmarks/replay; do
    compile "$path.cpp" $objects -o "$dir/${path##*/}"
done

sh tests/smoke.sh "$dir/pulse_demo"
"$dir/streams" "$dir/supervisor"
"$dir/queues"
"$dir/pulse_demo" 5
"$dir/supervisor" pipe
"$dir/supervisor" socket
sh tests/fanout.sh "$dir/fanout" spin
"$dir/layout" --quick
"$dir/replay" --quick
