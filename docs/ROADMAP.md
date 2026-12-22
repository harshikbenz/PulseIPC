# PulseIPC implementation guide

**Stage 1 covers P00–P15 below. [Stage 2 covers P16–P24](STAGE2.md).** CPU scheduling is reserved for MiniOS.

Deliver the same ordered stream of market events to several local processes. Find out what each transport costs when a reader falls behind.

You write the message format, process supervisor, queues, delivery policy, tests and benchmarks. Linux supplies the system calls, scheduler and virtual memory.

All core phases have executable examples or tests. Each phase below links to its lesson and implementation. Follow the [README](../README.md) to build first.

## Repository map

- `apps/` — Launch the demo, supervisor and consumers.

- `include/pulse/ + src/` — Separate public interfaces from implementation.

- `tests/ + benchmarks/` — Check correctness before measuring speed.

- `docs/ + reports/` — Keep lessons, decisions and reproducible results.

## P00 — [First session](phases/P00.md)

Five rows match the fixture. Counts 0 and 1000001 fail without emitting a record. Explain why an event sequence number helps detect loss even when two prices are identical.

## From records to processes

How can we tell that a message survived the trip?

### P01 — Define the wire format

A struct describes fields in memory. A wire format defines exactly which bytes cross the boundary.

**Build**  Keep the CSV demonstration. Add a separate 24-byte, little-endian format with sequence (8), instrument ID (4), price in ticks (8) and quantity (4). Use unsigned fields for this demo and map DEMO to ID 1.

[Read the P01 lesson](phases/P01.md) · [`include/pulse/tick.hpp`](../include/pulse/tick.hpp) · [`src/codec.cpp`](../src/codec.cpp) · [`tests/streams.cpp`](../tests/streams.cpp)

**Pass when**  Round-trip five events. Check the first against hand-written bytes and reject lengths 23 and 25. Explain why sizeof(Tick) might differ from 24.

### P02 — Launch and reap a worker

A child inherits open descriptors at fork. A successful exec replaces the program running in that process.

**Build**  Write a small supervisor. Start one consumer using fork and exec, then inspect its exit status using waitpid. Wrap owned descriptors in a move-only C++ type that closes them on destruction.

[Read the P02 lesson](phases/P02.md) · [`apps/supervisor.cpp`](../apps/supervisor.cpp) · [`src/process.cpp`](../src/process.cpp) · [`include/pulse/posix.hpp`](../include/pulse/posix.hpp)

**Pass when**  Run a valid worker and a deliberately missing executable. Verify distinct outcomes, no zombies and no duplicated buffered output.

### P03 — Transfer events through a pipe

A pipe carries bytes. A read can return part of a record or bytes from several records.

**Build**  Close unused ends immediately. Loop on short reads and writes, retry interruptions and distinguish end-of-stream between records from a truncated final record. Handle a vanished reader.

[Read the P03 lesson](phases/P03.md) · [`src/stream.cpp`](../src/stream.cpp) · [`tests/streams.cpp`](../tests/streams.cpp)

**Pass when**  Split one record into 7 and 17 bytes. Replay 10,000 events and match every field. Close after byte 23 and require failure without a hang.

## Three routes for the same data

What changes when the kernel stops carrying each payload?

### P04 — Add a Unix domain socket

A stream socket supports two-way conversation. The application still owns framing.

**Build**  Start with a local SOCK_STREAM socket pair. Reuse the pipe codec, send a final count back and define what happens when either peer disconnects. Keep partial input until a complete frame arrives.

[Read the P04 lesson](phases/P04.md) · [`src/process.cpp`](../src/process.cpp) · [`src/stream.cpp`](../src/stream.cpp) · [`tests/streams.cpp`](../tests/streams.cpp)

**Pass when**  Coalesce two messages, fragment a third and disconnect mid-frame. Compare decoded records to the pipe output and check the acknowledgement.

### P05 — Map one shared region

Two processes can map the same storage at different addresses. A pointer from one may be meaningless in the other.

**Build**  Create a unique shm_open object, set its size with ftruncate and use MAP_SHARED. Store offsets and a versioned header. Send a ready signal over a pipe after the writer finishes. Give one owner cleanup duty.

[Read the P05 lesson](phases/P05.md) · [`src/region.cpp`](../src/region.cpp) · [`include/pulse/region.hpp`](../include/pulse/region.hpp) · [`tests/queues.cpp`](../tests/queues.cpp)

**Pass when**  Read the same five records from a second process. Reject a short mapping or wrong version. After both exit, verify that the name is gone.

### P06 — Build the circular buffer

A fixed number of slots can serve an unbounded stream by reusing freed positions.

**Build**  First write a single-threaded bounded queue. Keep read and write positions plus occupancy. Implement try_push and try_pop with explicit full and empty results. Never overwrite unread data.

[Read the P06 lesson](phases/P06.md) · [`include/pulse/ring.hpp`](../include/pulse/ring.hpp) · [`tests/queues.cpp`](../tests/queues.cpp)

**Pass when**  With three slots, push A B C, reject D, pop A, then push D. The drain order must be B C D. Repeat at capacity one and across many wraps.

## Sharing the queue safely

Who owns each slot, and when may it be reused?

### P07 — Establish a locking baseline

A mutex protects a shared condition. A wakeup only tells the waiter to check that condition again.

**Build**  Put a process-shared pthread mutex and two process-shared condition variables in the region. Wait in loops for space or data. Add closed state and wake both sides on shutdown. Try process-shared semaphores as a variant.

[Read the P07 lesson](phases/P07.md) · [`include/pulse/blocking.hpp`](../include/pulse/blocking.hpp) · [`tests/blocking.cpp`](../tests/blocking.cpp) · [`tests/ipc_stress.cpp`](../tests/ipc_stress.cpp)

**Pass when**  Use two slots and a slow reader. Check order, zero loss and clean exit when the queue closes while either side is blocked.

### P08 — Build a single-producer queue

In an SPSC queue one producer publishes a slot and one consumer releases it. The order of those operations matters.

**Build**  Start with two threads. Write payload before release-storing the write index. Acquire it before reading. Mirror the handoff for slot reuse. For separate processes require documented IPC-safe lock-free atomics, otherwise use phase 07.

[Read the P08 lesson](phases/P08.md) · [`include/pulse/spsc.hpp`](../include/pulse/spsc.hpp) · [`tests/queues.cpp`](../tests/queues.cpp) · [`tests/ipc_stress.cpp`](../tests/ipc_stress.cpp)

**Pass when**  Compare one million tagged events to the baseline. Exercise wraparound and stalls. Write down both ordering arguments. A successful stress run alone cannot prove correctness.

### P09 — Deliver to several consumers

Fan-out gives every subscriber a copy. One work queue would divide the events among workers.

**Build**  Give each consumer a separate bounded queue. Implement lossless mode first, where the slowest reader can stall the producer. Then add an explicit drop-new mode with per-reader counters and sequence checks.

[Read the P09 lesson](phases/P09.md) · [`apps/fanout.cpp`](../apps/fanout.cpp) · [`tests/fanout.sh`](../tests/fanout.sh)

**Pass when**  Pause one of three readers. In lossless mode all receive the full stream after draining. In drop mode each reader must account for every event as delivered or dropped.

## Measuring a system under load

Which costs belong to the transport, and which belong to the test?

### P10 — Investigate cache contention

Two counters on the same cache line can interfere even when different cores update different variables.

**Build**  Compare adjacent and separated indices with identical logic. Record CPU placement, try affinity on Linux and measure first touch versus pre-touched pages. Change one variable per experiment.

[Read the P10 lesson](phases/P10.md) · [`benchmarks/layout.cpp`](../benchmarks/layout.cpp) · [`reports/linux/layout.csv`](../reports/linux/layout.csv)

**Pass when**  Repeat each configuration five times. Record CPU time, page faults and throughput even if the predicted improvement disappears. Mark virtualized runs.

### P11 — Replace spinning with wakeups

Readiness says that work may be available. A notification count need not equal the number of queued messages.

**Build**  Add an eventfd for each consumer and watch it with epoll. Start with level-triggered readiness and a notification after each enqueue. Drain the counter, then the queue. Provide a shutdown wakeup.

[Read the P11 lesson](phases/P11.md) · [`include/pulse/notify.hpp`](../include/pulse/notify.hpp) · [`tests/fanout.sh`](../tests/fanout.sh) · [`tests/ipc_stress.cpp`](../tests/ipc_stress.cpp)

**Pass when**  Alternate long idle gaps with bursts. Verify the last record drains, idle shutdown completes and no consumer sleeps forever with unread data.

### P12 — Run a fair comparison

The median describes a typical event. The 99th percentile describes the slower end of the observed distribution.

**Build**  Compare pipe, socket, blocking shared memory and supported SPSC modes using identical messages. Measure same-host monotonic time from before send to completed receive. Separate paced and maximum-rate trials.

[Read the P12 lesson](phases/P12.md) · [`benchmarks/replay.cpp`](../benchmarks/replay.cpp) · [`reports/final.md`](../reports/final.md)

**Pass when**  After warm-up run five trials per mode. Save raw counts, elapsed time, CPU, drops, p50, p99 and p99.9. Report sample sizes and the clock overhead. Do not rank lossy runs as lossless.

## Recovery and integration

What happens when a reader disappears in the middle of a run?

### P13 — Stop and recover cleanly

A process may die while a resource is still in use. The supervisor must know what it owns.

**Build**  Handle termination in the normal event loop. Stop new sends, drain if possible and reap children. On abrupt peer death use bounded shutdown, retire the whole session and recreate resources under a fresh ID. Report incomplete delivery.

[Read the P13 lesson](phases/P13.md) · [`include/pulse/child.hpp`](../include/pulse/child.hpp) · [`apps/fanout.cpp`](../apps/fanout.cpp) · [`tests/fanout.sh`](../tests/fanout.sh)

**Pass when**  Kill a reader while its queue is full. Verify a bounded exit, no zombies or stale session objects, explicit missing counts and a successful fresh run.

### P14 — Replay into the order book

Transport correctness and order-book correctness can be checked independently using the same input.

**Build**  Inspect the simulator's command API. Add a versioned order-event format with order ID, action, side, price and size. Keep the original tick demo separate. Run a direct reference replay and feed the same orders through IPC.

[Read the P14 lesson](phases/P14.md) · [`adapters/orderbook/orders.hpp`](../adapters/orderbook/orders.hpp) · [`adapters/orderbook/replay.cpp`](../adapters/orderbook/replay.cpp)

**Pass when**  Submit a resting buy of 10 at 100 and a crossing sell of 4 at 100. Both paths should leave 6 bid at 100. Compare trades and final depth after cancels too.

### P15 — Publish the evidence

A useful result lets another developer reproduce a surprising observation or challenge a claim.

**Build**  Write one command for a short demo and one for a full benchmark. Capture revision, host, transport options, workload and raw CSV. Chart CPU cost against p99 at fixed offered rates. Keep a section for negative results.

[Read the P15 lesson](phases/P15.md) · [`README.md`](../README.md) · [`scripts/demo.sh`](../scripts/demo.sh) · [`scripts/benchmark.sh`](../scripts/benchmark.sh) · [`reports/final.md`](../reports/final.md)

**Pass when**  Start from a clean checkout. Rebuild, run tests, reproduce the demo and explain one trade-off using a measured result. Do not claim an untested speedup.

## When the consumer stops

**Set the conditions**  Give a consumer two empty slots and pause it. Publish events 1, 2 and 3, in that order. Record what the producer does at the third event.

**Lossless mode**  Slots contain 1 and 2. The third send waits. Once the consumer removes 1, the producer can publish 3. After draining, the receiver has 1, 2, 3 and the drop counter is zero.

**Drop-new mode**  The producer refuses 3 and increments that reader’s drop counter. Resume the reader, drain both slots and send 4. The observed order is 1, 2, 4. The counter explains the gap.

**Interpret the numbers**  For each reader after draining, offered equals delivered plus dropped in a completed run. If a process dies, report unaccounted records separately. A fast result obtained by dropping messages answers a different question.

## Stage 2

Continue to [the nine implemented extensions](STAGE2.md) for memory pools, a custom allocator, spin and futex locks, durable replay, hardware profiling, event dispatch, work stealing, a loopback multicast feed and zero-copy queue handoff. CPU scheduling policy remains part of MiniOS.

## References

- [Linux pipes and end-of-file behavior](https://man7.org/linux/man-pages/man7/pipe.7.html)

- [POSIX shared memory lifecycle](https://man7.org/linux/man-pages/man3/shm_open.3.html)

- [Linux event notification](https://man7.org/linux/man-pages/man2/eventfd.2.html)
