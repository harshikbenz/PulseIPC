#!/bin/sh
# Direct compiler path for macOS and the portable subset of Linux.
set -eu
cd "$(dirname "$0")/.."
dir=build-stage2-portable
mkdir -p "$dir"
compile() {
    "${CXX:-c++}" -std=c++20 -Wall -Wextra -Wpedantic -Iinclude -O2 -pthread "$@"
}
objects=""
for unit in codec process region log stream; do
    compile -c "src/$unit.cpp" -o "$dir/$unit.o"
    objects="$objects $dir/$unit.o"
done
for test in allocators journal workers slots queues; do
    compile "tests/$test.cpp" $objects -o "$dir/$test"
    "$dir/$test"
done
compile apps/journal.cpp $objects -o "$dir/ticklog"
compile apps/stage2.cpp $objects -o "$dir/stage2"
compile benchmarks/profile.cpp $objects -o "$dir/profile"
"$dir/profile"
sh tests/pipeline.sh "$dir/stage2" "$dir/ticklog" generated
