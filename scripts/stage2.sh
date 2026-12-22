#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
dir=build-stage2
cmake -S . -B "$dir" -DCMAKE_BUILD_TYPE=Release
cmake --build "$dir" --parallel 3
ctest --test-dir "$dir" --output-on-failure
out=$(mktemp -d "$dir/run.XXXXXX")
"$dir/profile"
"$dir/stage2" generated "$out/generated.bin"
if [ "$(uname -s)" = Linux ]; then
    "$dir/stage2" multicast "$out/multicast.bin"
    cmp "$out/generated.bin" "$out/multicast.bin"
    echo "Multicast and generated logs match byte for byte"
fi
echo "Replay with $dir/ticklog replay $out/generated.bin"
