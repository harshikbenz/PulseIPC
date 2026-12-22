# PulseIPC

[![Linux build and tests](https://github.com/harshikbenz/PulseIPC/actions/workflows/ci.yml/badge.svg)](https://github.com/harshikbenz/PulseIPC/actions/workflows/ci.yml)

PulseIPC is a C++20 lab for moving synthetic market data between processes on one host. Follow a tick from a CSV generator to a binary stream, a shared-memory queue and three independent readers. A separate adapter replays versioned orders through the [C++20 Order Book Simulator](https://github.com/harshikbenz/C-20-Orderbook-Simulator).

**[Start learning](docs/phases/P00.md)** · **[Phase guide](docs/ROADMAP.md)** · **[Measured results](reports/final.md)** · **[Raw trials](reports/linux/replay.csv)**

## Stage 2 · Advanced extensions implemented

Stage 1 (P00–P15) built and measured the IPC transports. Stage 2 (P16–P24) adds nine extensions. The [Stage 2 walkthrough](docs/STAGE2.md) follows one market tick from receipt through storage, recovery and parallel replay.

**CPU scheduling is reserved for MiniOS.** PulseIPC distributes tasks among worker threads and can request CPU affinity. Linux still decides when threads run. We will implement priority, MLFQ and lottery scheduling in the separate xv6 kernel project.

| Phase | Extension | What you can run |
| --- | --- | --- |
| [16](docs/phases/P16.md) | Slab allocator and memory pool | Reuse aligned slots for work descriptors |
| [17](docs/phases/P17.md) | Custom variable-size allocator | Compare first fit and best fit, split and merge mapped blocks |
| [18](docs/phases/P18.md) | Spinlock and Linux futex mutex | Exercise lock contention across four threads |
| [19](docs/phases/P19.md) | Persistent message log | Commit, recover and replay checksummed ticks |
| [20](docs/phases/P20.md) | Hardware profiling | Request cycles, instructions, cache misses and branch misses on Linux |
| [21](docs/phases/P21.md) | Linux event reactor | Dispatch socket, timer and event notifications with epoll |
| [22](docs/phases/P22.md) | Worker pool | Distribute jobs, steal pending tasks and return results through futures |
| [23](docs/phases/P23.md) | UDP multicast | Receive synthetic ticks on Linux loopback and validate frame lengths |
| [24](docs/phases/P24.md) | Zero-copy queue handoff | Fill and inspect SPSC slots directly, including across processes |

### Try Stage 2

On Linux, run `sh scripts/stage2.sh`. On macOS with Apple Clang, run `sh scripts/stage2-portable.sh`. Both commands start in the repository root.

The demo reopens a 32-tick log and checks four parallel batches against a serial calculation. Expect `verified=32 batches=4 lots=336 tick_lots=3360326`. Linux also compares the multicast and generated logs byte for byte. Performance counters depend on host support. The queue avoids an extra payload copy at handoff. Kernel and file operations still move data.

## Run the Stage 1 project

For the full project use 64-bit Linux, a C++20 compiler, CMake 3.20+, POSIX shell, Git and Python 3. The standalone build uses the system libraries. On Debian or Ubuntu the relevant packages are `build-essential cmake git python3`. The optional matching engine needs CMake 3.25+.

```sh
git clone https://github.com/harshikbenz/PulseIPC.git
cd PulseIPC
sh scripts/demo.sh
```

The script builds in `build-demo/`, runs CTest and prints example results. The deliberate crash during the recovery demonstration is expected. It affects a child created by the demo. After recovery all three new readers should report 10,000 received and zero missing.

### Explore one experiment at a time

| Command from the repository root | What to observe |
| --- | --- |
| `./build-demo/pulse_demo 5` | Five predictable CSV rows with prices in ticks |
| `./build-demo/supervisor exec ./build-demo/supervisor` | A reaped worker and exit status 0 |
| `./build-demo/supervisor pipe` | 10,000 framed records verified across processes |
| `./build-demo/supervisor socket` | The same stream plus a return count |
| `./build-demo/fanout lossless` | A slow subscriber delays the publisher |
| `./build-demo/fanout drop` | Reader zero retains two records and drops 9,998 |
| `./build-demo/fanout burst event` | Linux eventfd and epoll wake readers across idle gaps |
| `./build-demo/fanout recover` | A failed session followed by a fresh successful session |
| `./build-demo/layout` | Counter placement and first-touch trials |
| `./build-demo/replay --quick` | Short latency and throughput trials |
| `sh scripts/benchmark.sh` | Full Linux study, machine details, raw trial rows, medians and chart |

The CSV generator accepts counts 1 through 1,000,000 and defaults to 5. Other tools use fixed workloads so the acceptance tests are reproducible. None needs a live feed.

## Stage 1 transport measurements

![CPU and p99 latency at fixed load](reports/linux/comparison.svg)

At 20,000 events/s, the spinning reader used about two CPU cores together with its producer. Waiting on notifications used about 1.08 cores combined, with a higher median trial p99. The [report](reports/final.md) gives the sample sizes, outliers and results from one hosted VM.

## Build with the order book

From the PulseIPC root, run the following once to obtain the exact simulator revision used in CI. If you already have that checkout, pass its absolute directory directly. The build leaves the simulator source untouched.

```sh
git clone https://github.com/harshikbenz/C-20-Orderbook-Simulator.git build-lob
git -C build-lob checkout --detach 1277b2ee70609e51b4785ca81355c0052352a98a
sh scripts/demo.sh -DPULSE_LOB_DIR="$PWD/build-lob"
./build-demo/book_replay
```

The adapter supports GTC limit additions and cancels. Direct and pipe-fed replays must agree on all generated events and every snapshot. The first sell fills four of ten lots at 100. The remaining bid is six. Reconfigure with `-DPULSE_LOB_DIR=` to clear a cached simulator path.

## How the examples fit together

```mermaid
flowchart TD
    T[Deterministic tick] --> C[24-byte codec]
    C --> P[Pipe or Unix socket]
    P --> V[Sequence and field checks]
    C --> F[Fan-out publisher]
    F --> A[Ring for reader 1]
    F --> B[Ring for reader 2]
    F --> D[Ring for reader 3]
    A --> G[Per-reader accounting]
    B --> G
    D --> G
    O[Versioned orders] --> H[Direct and pipe replays]
    H --> M[Compare events and book snapshots]
```

The shared-memory examples use a parent and its forked children. Each single-producer, single-consumer (SPSC) queue has one writer and one reader. The examples assume a coherent shared mapping and lock-free native 64-bit atomics on the same host and ABI. Interprocess atomic behavior is platform dependent. Linux also provides a process-shared mutex and condition-variable baseline. Files, pipes and queues are local to a run. The demo provides no durable recovery or exchange connectivity.

## Stage 1 learning path

| Phases | Read the lessons in sequence |
| --- | --- |
| 00–04 | [Build and link](docs/phases/P00.md) · [Binary layout](docs/phases/P01.md) · [Processes](docs/phases/P02.md) · [Pipes](docs/phases/P03.md) · [Sockets](docs/phases/P04.md) |
| 05–08 | [Mapping](docs/phases/P05.md) · [Ring buffer](docs/phases/P06.md) · [Blocking](docs/phases/P07.md) · [Memory ordering](docs/phases/P08.md) |
| 09–12 | [Fan-out](docs/phases/P09.md) · [CPU and memory](docs/phases/P10.md) · [Event notification](docs/phases/P11.md) · [Benchmarking](docs/phases/P12.md) |
| 13–15 | [Recovery](docs/phases/P13.md) · [Order book](docs/phases/P14.md) · [Evidence](docs/phases/P15.md) |

The lessons use the shorter `build/` directory name. To follow them literally, run the commands below. Alternatively substitute `build-demo/` after running the demo script.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel 3
ctest --test-dir build --output-on-failure
```

### Working on a Mac

The portable subset includes the CSV generator, pipes, sockets, inherited anonymous mappings, threaded SPSC checks, spin fan-out and two stream benchmarks. Linux adds named POSIX mappings, process-shared blocking tests, CPU placement, eventfd and epoll. Without CMake, run `sh scripts/portable.sh` from the project root to compile and exercise the portable programs with Apple Clang. Start with the [Phase 0 compiler commands](docs/phases/P00.md) to study the build one step at a time. For the full Linux result, see [GitHub Actions](https://github.com/harshikbenz/PulseIPC/actions).
