# Linux thread scheduling

[Projects](../README.md) · [Worker lifecycle](sched_demo.c) · [CLI validation](config.c) · [Trace writer](trace.c) · [Tests](tests/test_sched.py)

Run POSIX threads on one logical CPU and compare **elapsed time** with **CPU time**. Each worker spins for three rounds. The default mode prints one line at the beginning of each round. Trace mode records the same workload in memory and writes a CSV after all workers finish.

## Try it on Linux

From this directory, use a C11 compiler, Linux pthreads and Make. The default experiment needs no real-time privileges.

```sh
make
./sched_demo -n 3 -t 0.02 -s NORMAL,NORMAL,NORMAL -p -1,-1,-1
./sched_demo -n 3 -t 0.02 -s NORMAL,NORMAL,NORMAL -p -1,-1,-1 --trace -
```

The first command after the build prints nine lines such as `Thread 0 is running`. Each ID appears three times. The order can vary between runs.

| Argument | Meaning |
| --- | --- |
| `-n` | Positive worker count. IDs start at zero. |
| `-t` | Wall-time target in seconds per round, at least one nanosecond. |
| `-s` | One comma-separated policy per worker, either `NORMAL` or `FIFO`. |
| `-p` | Matching priorities. Use `-1` for `NORMAL` and a supported real-time priority for `FIFO`. |
| `--trace FILE` | Write CSV to the given path, replacing an existing file. Use `-` for standard output. |

### Compare scheduling policies

In a disposable Linux guest configured for real-time scheduling, compare one normal worker and two FIFO workers.

```sh
./sched_demo -n 3 -t 0.01 -s NORMAL,FIFO,FIFO -p -1,10,20 --trace mixed.csv
```

Linux maps the normal policy to `SCHED_OTHER` with priority zero. A runnable FIFO worker can preempt lower-priority work on that CPU. Keep the experiment short. If the kernel denies FIFO scheduling, the program reports the failure, wakes any waiting workers and exits with a nonzero status. See [Linux scheduler policies and permissions](https://man7.org/linux/man-pages/man7/sched.7.html).

## Read a trace

Use the [trace renderer](../tools/trace.py) to plot a fresh run with the Python 3 standard library.

```sh
mkdir -p ../build
./sched_demo -n 3 -t 0.02 -s NORMAL,NORMAL,NORMAL -p -1,-1,-1 --trace ../build/normal.csv
python3 ../tools/trace.py ../build/normal.csv -o ../build/normal.svg
```

![Example of a recorded scheduling experiment](../docs/scheduler.svg)

The writer sorts completed rounds by their start times. The [Linux clock definitions](https://man7.org/linux/man-pages/man2/clock_gettime.2.html) explain why the two time measurements can differ.

| CSV fields | Interpretation |
| --- | --- |
| `thread`, `round` | Worker ID and round number from 1 to 3. |
| `policy`, `priority`, `cpu` | Verified policy, kernel priority and logical CPU at startup. |
| `start_ns`, `end_ns` | Round boundaries relative to a common `CLOCK_MONOTONIC` origin. |
| `cpu_ns` | CPU time consumed by this worker during that round, measured with `CLOCK_THREAD_CPUTIME_ID`. |

Two overlapping rows on a single CPU mean both rounds were in progress during part of the same interval. A preempted worker's deadline continues to advance. The difference between elapsed and CPU time can include preemption and measurement overhead. The trace does not identify exact context switches.

## Startup and failure handling

1. Validate both lists before starting workers. Choose the first CPU allowed by the caller's affinity mask, which may exclude CPU 0.
2. Set scheduling attributes explicitly. Each worker [inherits the CPU mask](https://man7.org/linux/man-pages/man3/pthread_create.3.html), verifies its CPU and policy, then enters a cancellable start gate.
3. The last arrival records the shared clock origin and releases the group. A setup failure cancels the gate even if some workers have yet to arrive.
4. Workers own separate sample slots. The main thread joins every created worker before reading those slots or writing a trace.

## Build and test

```sh
make test
make riscv
make clean
```

- `make test` builds the native executable and runs Python 3 integration tests. A [test-only linker shim](tests/fail_second.c) denies the second thread creation to exercise cancellation without requesting real-time privileges.
- `make riscv` builds a static `sched_demo.riscv` for a RISC-V Linux guest. The default compiler is `riscv64-linux-gnu-gcc`. Override its prefix with `CROSS_COMPILE` if needed. For the full guest workflow, use `make qemu` from the [repository root](../README.md).
- `make clean` removes binaries and keeps saved traces.
