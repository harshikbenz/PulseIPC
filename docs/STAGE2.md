# Stage 2 · Advanced systems programming

The goal is to receive the same 32 synthetic ticks along two paths, write them to separate files and recover identical results after closing and reopening those files. Stage 2 builds on the [Stage 1 codec](../src/codec.cpp) and [SPSC ring](../include/pulse/spsc.hpp). The [original latency study](../reports/final.md) measures the Stage 1 transports only.

## Start with one experiment

On Linux, run `sh scripts/stage2.sh` from the project root. This builds the default targets using CMake, runs the tests, profiles a separate one-million-tick workload and compares the two log files byte for byte. Logs stay under a fresh directory in `build-stage2/`.

On macOS, run `sh scripts/stage2-portable.sh`. This uses Apple Clang directly and exercises the generated path. The tests use temporary files. Linux adds futex, hardware counter requests, epoll, timerfd and IPv4 multicast.

To configure the build directory used in individual lessons on either system with CMake installed, run

```sh
cmake -S . -B build-stage2 -DCMAKE_BUILD_TYPE=Release
cmake --build build-stage2 --parallel 3
ctest --test-dir build-stage2 --output-on-failure
```

## Follow one tick

```mermaid
flowchart TD
    G[Generate a binary tick] --> Q[SPSC slot]
    T[Linux timer] --> P[UDP publisher]
    P --> M[Loopback multicast]
    M --> R[epoll callback]
    R --> Q
    Q --> V[Check fields and sequence]
    V --> L[Sync payload and commit tag]
    L --> O[Reopen and validate log]
    O --> W[Two workers process four slices]
    W --> C[Compare totals with serial calculation]
```

1. The default source places a generated record in a ring slot. Linux also sends the record to a multicast group restricted to the local machine. The UDP receiver writes into the slot directly.
2. A consumer validates sequence, instrument, price and quantity. A canceled write never advances the tail. A failed consumer never releases the head.
3. The journal writes the canonical tick, checksum and commit tag. A new log object reopens the file and validates its committed prefix before replay.
4. A fixed-size slab holds four work descriptors. An arena supplies storage for four partial results. Two workers read independent ranges of eight ticks each. Each result has one writer. A small lock guards the completion count. Futures tell the owner when it can safely reclaim the descriptors.
5. Both paths must produce `verified=32 batches=4 lots=336 tick_lots=3360326`. The 16 pairs of quantities 10 and 11 explain the 336 lots. The last number sums integer price ticks times quantity.

## Inspect a saved log

Choose a new directory so an earlier experiment stays intact. On the portable compiler path, substitute `build-stage2-portable` for `build-stage2`.

```sh
dir=$(mktemp -d)
./build-stage2/stage2 generated "$dir/feed.bin"
./build-stage2/ticklog replay "$dir/feed.bin"
./build-stage2/profile
```

Column order is sequence, instrument ID, price in ticks and quantity. Creation fails if the path exists. Replay takes an exclusive lock and needs write access. A process exiting midway through the last uncommitted payload can leave a reusable slot. The reader rejects invalid committed data. The log has a fixed capacity and a single owner.

## Lessons and checks

| Phase | Implementation | Acceptance test |
| --- | --- | --- |
| [P16](phases/P16.md) | Fixed-size memory pool | Check alignment, exhaustion, constructor failure and reuse |
| [P17](phases/P17.md) | Variable-size allocator | Split blocks, reuse a hole, coalesce to original capacity |
| [P18](phases/P18.md) | Spinlock and Linux futex mutex | Account for 200,000 increments per lock across four threads |
| [P19](phases/P19.md) | Persistent mapped tick log | Recover an incomplete append and detect committed corruption |
| [P20](phases/P20.md) | CPU profiling | Validate a million ticks and report counter availability |
| [P21](phases/P21.md) | Linux event loop | Handle timer, eventfd, registration removal and UDP readiness |
| [P22](phases/P22.md) | Thread pool with work stealing | Steal a blocked worker's pending task and drain 1,000 results |
| [P23](phases/P23.md) | UDP multicast | Reject wrong sizes and replay the exact generated sequence |
| [P24](phases/P24.md) | Direct slot access | Transfer 100,000 noncopyable payloads across processes |

## Verification

[Linux CI run 51067153507](https://github.com/harshikbenz/PulseIPC/actions/runs/51067153507) verified all 18 tests with the order book and 17 standalone. The generated and multicast logs matched byte for byte. The runner denied access to all four hardware counters. The fallback verified 1,000,000 records and the sequence sum 500000500000. These results establish functional correctness for the tested inputs.

## What the results mean

- **Hardware counters** depend on host permissions and virtual CPU support. The profiler reports unavailable events explicitly and keeps the elapsed time, page faults and context switches. It never changes machine-wide settings.
- **Zero-copy** applies to the queue handoff. The UDP stack, serialization and mapped file still move data. The example runs the ring publisher and consumer synchronously in the reactor. A separate test verifies the same slot API across a fork.
- **Durability and latency** are different experiments. Two synchronous flushes per record make it easy to study interrupted appends. They also block the reactor. No production latency or power-loss guarantee follows from these tests.
- **CPU scheduling belongs to MiniOS.** This thread pool chooses a task for an available worker. Linux chooses when and where that thread runs. Kernel priority, MLFQ and lottery scheduling belong in the xv6 project. MPMC queues, NUMA and huge pages remain optional research topics.
