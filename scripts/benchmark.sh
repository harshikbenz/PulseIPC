#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
if [ "$(uname -s)" != Linux ]; then echo "The five-mode study requires Linux." >&2; exit 2; fi
cmake -S . -B build-study -DCMAKE_BUILD_TYPE=Release
cmake --build build-study --parallel 3
ctest --test-dir build-study --output-on-failure
out=$(mktemp -d build-study/run.XXXXXX)
{
    git rev-parse HEAD
    git status --short
    uname -srm
    c++ --version
    cmake --version
    lscpu
    echo "Release build, unpinned transport trials, VM type if detected"
    if command -v systemd-detect-virt >/dev/null; then systemd-detect-virt || true; fi
} > "$out/host.txt"
./build-study/layout > "$out/layout.csv"
./build-study/replay > "$out/replay.csv"
python3 scripts/summarize.py "$out"
cat "$out/summary.csv"
echo "Results in $out"
