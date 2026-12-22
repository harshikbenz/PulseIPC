# PulseIPC

How much does it cost to deliver the same market events to several processes on one Linux machine? PulseIPC will compare pipes, Unix domain sockets and shared memory with the same input and correctness checks.

**Phase 0 is available.** A single C++20 program prints a repeatable synthetic CSV feed. It runs locally without a data subscription. Process communication, order book integration and performance results are future milestones.

## Run the demo

From the repository root on Linux or macOS, use a C++20 compiler and a POSIX shell.

```sh
mkdir -p build
c++ -std=c++20 -Wall -Wextra -Wpedantic apps/pulse_demo.cpp -o build/pulse_demo
./build/pulse_demo 5
sh tests/smoke.sh ./build/pulse_demo
```

```csv
seq,symbol,price_ticks,qty
1,DEMO,10000,10
2,DEMO,10001,11
3,DEMO,10002,10
4,DEMO,10000,11
5,DEMO,10001,10
```

The optional count defaults to 5 and accepts decimal integers from 1 through 1,000,000. Redirect standard output to save a feed. Invalid arguments produce an error on standard error and exit code 2. A detected output failure produces exit code 1.

## Build with CMake 3.20 or newer

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

The [Linux workflow](.github/workflows/ci.yml) uses these commands. On a Debian or Ubuntu development machine, the initial tools are available in the packages `build-essential`, `cmake` and `git`. Check the compiler and CMake versions before building.

## Learn by building

Start with the [Phase 0 walkthrough](docs/phases/P00.md). Predict the sixth event, trace one row through the [generator](apps/pulse_demo.cpp) and see how the [test](tests/smoke.sh) detects a wrong price.

| Phase | Goal | Status |
| --- | --- | --- |
| 00 | Generate and verify an ordered feed | Implemented |
| 01–03 | Encode fixed-size events, launch a worker and transfer 10,000 events through a pipe | Next |
| 04–06 | Compare sockets and shared memory, build a ring buffer | Planned |
| 07–09 | Synchronize readers and handle slow consumers | Planned |
| 10–12 | Measure cache effects, wakeups, throughput and tail latency | Planned |
| 13–15 | Handle crashes, integrate the order book and publish a reproducible study | Planned |

See the [full build plan](docs/ROADMAP.md) for acceptance tests. Each phase gets its own [lab notes](docs/phases/TEMPLATE.md) with a prediction, design, reproduction steps and a failure case.
