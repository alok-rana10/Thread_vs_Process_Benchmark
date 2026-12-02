# Comparative Analysis of Thread and Process Performance

A Linux command-line C project for measuring process and thread creation,
communication/synchronization round-trip latency, and resident memory usage.
Measurements are produced by the system running the program; the project does
not include sample or fabricated benchmark results.

## Project site

The static project overview is published with GitHub Pages at
<https://alok-rana10.github.io/Thread_vs_Process_Benchmark/>. Pages hosts the
documentation only; the C command-line benchmark must be built and run on Linux
or WSL2.

## Requirements

- Ubuntu, another Linux distribution, or WSL2 running Linux
- GCC and GNU Make
- POSIX threads and Linux `/proc`

On Ubuntu/WSL2, install the build tools if needed:

```sh
sudo apt update
sudo apt install build-essential
```

## Build and run

From this directory:

```sh
make
./build/thread_vs_process_benchmark
```

To remove the generated executable:

```sh
make clean
```

The Makefile builds as C11 with `-Wall -Wextra -Wpedantic` and uses `-pthread`
for compilation and linking.

## Menu

- **2. Process Benchmark** — enter a child-process count (1–64) and the number
  of pipe round trips per child (1–10,000).
- **3. Thread Benchmark** — enter a thread count (1–64) and the number of
  condition-variable round trips per thread (1–10,000).
- **4. Compare Processes and Threads** — runs both benchmarks in sequence,
  prompting for each configuration, then prints a comparison table and an
  interpretation based on those run-time measurements.
- **5. Exit**

For example, to exercise each benchmark with a small workload, choose option 2
or 3 and enter `2` workers and `100` round trips. Option 4 asks for both sets
of inputs. Results vary with the machine, operating system, load, and
configuration.

## Project layout

```text
Thread_vs_Process_Benchmark/
├── .gitignore
├── LICENSE
├── Makefile
├── README.md
├── index.html
├── include/
│   ├── benchmark_utils.h
│   ├── comparison.h
│   ├── memory_monitor.h
│   ├── process_benchmark.h
│   └── thread_benchmark.h
└── src/
│   ├── benchmark_utils.c
│   ├── comparison.c
│   ├── main.c
│   ├── memory_monitor.c
│   ├── process_benchmark.c
    └── thread_benchmark.c
```

## Measurements and interpretation

### Processes

- Each child's creation duration is timed around the parent's `fork()` call
  using `clock_gettime(CLOCK_MONOTONIC)`. Pipe setup is outside that interval.
- Two unidirectional pipes carry a byte from the parent to the child and back.
  The reported latency is the average round-trip duration per exchange.
- The child RSS is read from `VmRSS` in `/proc/<pid>/status` while the child is
  alive. RSS includes resident shared pages; summing the children can count
  shared pages more than once.
- Children close their pipe descriptors, and the parent closes its endpoints
  and collects child exit status with `waitpid()`.

### Threads

- Each worker's creation duration is timed around `pthread_create()`.
- A worker and the main thread exchange condition-variable signals under a
  mutex. The reported value is the average synchronization round-trip duration.
- `/proc/<pid>/status` gives process-wide RSS, not a separate RSS value for
  each thread. The benchmark reports RSS before and after creating workers and
  divides the change by the number of threads as a rough estimate. Thread
  stacks may be reserved virtually without all their pages becoming resident,
  and RSS can fluctuate; this estimate is not an isolated per-thread memory
  measurement.
- Workers are joined and mutexes and condition variables are destroyed.

### Important limitation

Neither pipe round-trip latency nor condition-variable round-trip latency is a
direct measurement of context-switch time. Both include synchronization,
communication, scheduling, and other system overhead. The comparison reports
these measured latencies as estimates, not as context-switch timings.

The comparison's percentage change uses the process measurement as its
baseline:

```text
(thread value - process value) / process value * 100
```

If the process baseline is zero, or the thread RSS change is negative, the
percentage is reported as unavailable. The memory comparison is approximate:
average child RSS and per-thread process RSS change are related estimates, but
they are not identical or fully like-for-like measurements.

## Manual checks

After building, try:

1. Choose option 2 with one child and a small round-trip count; confirm a
   creation duration, child RSS, and pipe round-trip latency are displayed.
2. Choose option 3 with one thread and a small round-trip count; confirm
   creation duration, condition-variable latency, and before/after process RSS
   are displayed.
3. Choose option 4 and enter small values for both runs; confirm the table is
   computed from those runs and includes the measurement caveats.
4. Enter an out-of-range worker or round-trip count; confirm the prompt asks
   for a value in range.
5. Choose option 5 and confirm the application exits.
