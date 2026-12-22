#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
cmake -S . -B build-demo -DCMAKE_BUILD_TYPE=Release "$@"
cmake --build build-demo --parallel 3
ctest --test-dir build-demo --output-on-failure
./build-demo/pulse_demo 5
./build-demo/supervisor pipe
./build-demo/supervisor socket
./build-demo/fanout lossless
./build-demo/fanout drop
./build-demo/fanout recover
if [ "$(uname -s)" = Linux ]; then ./build-demo/fanout burst event; fi
if [ -x build-demo/book_replay ]; then ./build-demo/book_replay; fi
