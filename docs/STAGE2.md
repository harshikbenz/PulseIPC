# Stage 2 · Advanced systems programming

Use the Stage 1 binary tick as the common data format. The baseline benchmarks remain separate. CPU scheduling policy is a MiniOS kernel exercise.

## Build

```sh
cmake -S . -B build-stage2 -DCMAKE_BUILD_TYPE=Release
cmake --build build-stage2 --parallel 3
ctest --test-dir build-stage2 --output-on-failure
```

## Lessons

1. [P16 · Fixed-size slab](phases/P16.md)
2. [P17 · Variable-size allocator](phases/P17.md)
3. [P18 · Spinlock and Linux futex](phases/P18.md)
4. [P19 · Persistent message log](phases/P19.md)
5. [P20 · Hardware profiling](phases/P20.md)

P21–P24 cover event dispatch, worker threads, a local multicast feed and direct access to queue slots.
