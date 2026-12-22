# What did the extra CPU buy?

At an offered rate of 20,000 ticks per second the spinning shared-memory reader delivered the lowest median trial p99, **0.130 µs**, while the producer and reader together consumed **2.000 CPU cores**. The event-driven version of the same ring used **1.078 cores** and reached **10.074 µs**. The producer itself busy-waits to pace traffic in both experiments.

For this workload I would start with a pipe if a reader cannot occupy a dedicated core. It delivered a median trial p99 of 9.094 µs with 1.059 cores of total CPU. I would retest spinning on dedicated hardware if the tail-latency budget demanded it. The producer, queue size, clock, CPU topology and other load can all change the choice.

![Median CPU cost and p99 latency for five modes at 20,000 events per second](linux/comparison.svg)

## Evidence

[Linux run 50979055678](https://github.com/harshikbenz/PulseIPC/actions/runs/50979055678) measured [revision 8ed4e7d](https://github.com/harshikbenz/PulseIPC/commit/8ed4e7dad891456a0f5c3ac04f2f9a38c672762b) in Release mode with GCC 15.2 on a GitHub-hosted x86-64 Linux VM with four logical CPUs. The transport processes were unpinned. The layout experiment pinned threads to logical CPUs 0 and 1. See [host details](linux/host.txt), [all 50 transport trials](linux/replay.csv), [20 layout trials](linux/layout.csv) and [calculated medians](linux/summary.csv).

All 3,000,000 measured ticks were checked for sequence and field equality. No measured run recorded a drop. This experiment has one publisher and one receiver. The separate three-reader demo intentionally drops events in one configuration.

## Fixed rate

Each cell shows the median of five independently calculated values. The last column counts sends over one 50 µs interval behind schedule. Latency starts at the actual send attempt. It excludes time already lost waiting to be scheduled.

| Mode | CPU cores | p50 (µs) | p99 (µs) | p99.9 (µs) | Late sends per 20,000 |
| --- | ---: | ---: | ---: | ---: | ---: |
| Pipe | 1.059 | 6.811 | 9.094 | 407.739 | 3 |
| Unix socket | 1.077 | 8.223 | 10.667 | 419.259 | 4 |
| Blocking ring | 1.074 | 7.230 | 15.694 | 20.150 | 7 |
| Spinning SPSC | 2.000 | 0.110 | 0.130 | 0.311 | 4 |
| Event SPSC | 1.078 | 7.271 | 10.074 | 77.566 | 11 |

The tails vary substantially. For example, individual event-mode p99s ranged from 8.763 to 153.560 µs. For the pipe, 99.9th-percentile latency was much higher than p99. A single favorable percentile can conceal bursts of delay. The summary does not pool samples across runs.

## Maximum-rate trials

These runs have no pacing. A faster producer may keep more messages queued. Compare throughput and delay together.

| Mode | Median events/s | p50 (µs) | p99 (µs) | p99.9 (µs) |
| --- | ---: | ---: | ---: | ---: |
| Pipe | 2,995,904 | 56.759 | 126.318 | 133.680 |
| Unix socket | 1,015,934 | 2.574 | 8.793 | 19.168 |
| Blocking ring | 4,082,687 | 59.640 | 77.732 | 83.851 |
| Spinning SPSC | 17,607,016 | 0.171 | 1.702 | 9.554 |
| Event SPSC | 2,131,805 | 0.611 | 1.082 | 4.638 |

The event reader can find already queued work without sleeping during sustained traffic. Its unpaced p99 was lower than the spinning reader's, but the corresponding throughput was also much lower. These are different operating points. Use the fixed-rate experiment for the CPU trade-off.

## Two checks that challenge simple explanations

- **Padding did not win here.** For one million integer transfers per run, adjacent indices had a median 167.60 million operations/s and 64-byte-separated indices reached 146.39 million. This is a small thread-only layout test with eight-byte values. CPU placement and virtualized topology constrain the interpretation. It does not isolate hardware cache misses directly.
- **First writes carried a cost.** Touching an 8 MiB region once per page caused a median 2,048 minor faults and took 4.019 ms. After pre-touching, the measured pass saw zero median minor faults and took 0.0168 ms. The initial work moved to setup.

## Method and limitations

1. Create fresh processes and queues for each trial. Each mode handles 1,000 warm-up records before a ready handshake. Rotate the order of modes across five rounds. Record 100,000 unpaced or 20,000 paced events per trial.
2. Prepend an eight-byte monotonic timestamp to the 24-byte binary tick. Start before admission and stop immediately after consuming the entire frame. This includes waiting for space. Encoding, final field validation and the order book are outside that event's measured interval. Validation still loads the receiver and affects following events.
3. Use kernel-default pipe and socket buffering. A zero in ring_slots means no application ring. Each shared queue has 256 slots. Each event-mode enqueue also signals an eventfd. No transport batches multiple sends in user code.
4. Compute nearest-rank percentiles on integer nanoseconds. The median elapsed interval between back-to-back clock reads was 20 ns. No clock correction was subtracted. CPU cores equal the combined change in process user and system CPU time divided by elapsed wall time. Measurement windows around the barrier differ slightly.
5. A paced producer catches up after delays. This can understate latency relative to planned arrival time. Track late sends, repeat on quiet physical hardware and examine longer runs before setting targets. The CSV files contain per-trial summaries. Individual timestamps are transient.

## Reproduce

From the repository root, run `sh scripts/benchmark.sh` on Linux with CMake, a C++20 compiler and Python 3. Each run gets a new timestamp-independent directory under `build-study/`. The script records the machine and revision, executes the correctness suite, writes both CSV files and renders an SVG. To recalculate the committed chart and table from the preserved CSV alone, run `python3 scripts/summarize.py reports/linux`.
