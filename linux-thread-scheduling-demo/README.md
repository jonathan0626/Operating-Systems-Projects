# Linux Thread Scheduling Demo

This project is a small Linux scheduling experiment written in C for **RISC-V Linux**. It creates multiple POSIX threads and assigns each thread a specific scheduling policy and priority so that the behavior of the Linux scheduler can be observed more clearly.

The program is designed to compare thread execution under:

- `SCHED_NORMAL` (`SCHED_OTHER`)
- `SCHED_FIFO`

It also binds execution to **CPU 0**, synchronizes thread startup with a **pthread barrier**, and uses a **busy-wait loop** instead of `sleep()` to make scheduler behavior easier to observe.

## Suggested Folder Name

`02-linux-thread-scheduling-demo`

## Suggested File Names

- `sched_demo.c`
- `Makefile`
- `README.md`

## Project Structure

```text
02-linux-thread-scheduling-demo/
├── README.md
├── Makefile
└── sched_demo.c
```

## What This Project Demonstrates

- Creating multiple POSIX threads with `pthread`
- Assigning thread scheduling policies explicitly
- Setting real-time priorities for `SCHED_FIFO`
- Binding both the process and worker threads to **CPU 0**
- Synchronizing thread start timing with `pthread_barrier_t`
- Observing scheduling differences through repeated CPU-bound execution

## Source Files

### `sched_demo.c`
The main program. It:

- parses command-line arguments
- validates scheduling policy and priority combinations
- creates threads with explicit scheduling attributes
- runs each thread three times in a CPU-bound loop
- prints execution messages to show scheduling order

### `Makefile`
Builds the program as a **static RISC-V executable** using:

```bash
riscv64-linux-gnu-gcc
```

The default output binary is:

```bash
sched_demo
```

## Build

```bash
make
```

To clean the build:

```bash
make clean
```

## Usage

```bash
./sched_demo -n <num_threads> -t <time_wait> -s <policy_list> -p <priority_list>
```

### Arguments

- `-n` : number of threads
- `-t` : busy-wait time in seconds for each execution round
- `-s` : comma-separated scheduling policy list (`NORMAL` or `FIFO`)
- `-p` : comma-separated priority list

## Policy and Priority Rules

- If a thread uses `NORMAL`, its priority must be `-1`
- If a thread uses `FIFO`, its priority must be within the valid Linux `SCHED_FIFO` priority range
- The number of entries in `-s` and `-p` must match `-n`

## Example Commands

### Example 1: all threads use normal scheduling

```bash
./sched_demo -n 3 -t 1.0 -s NORMAL,NORMAL,NORMAL -p -1,-1,-1
```

### Example 2: all threads use FIFO with different priorities

```bash
sudo ./sched_demo -n 3 -t 1.0 -s FIFO,FIFO,FIFO -p 10,20,30
```

### Example 3: mixed policies

```bash
sudo ./sched_demo -n 3 -t 1.0 -s NORMAL,FIFO,FIFO -p -1,10,20
```

## Expected Output Style

The program prints messages such as:

```text
Thread 0 is running
Thread 0 is running
Thread 0 is running
Thread 1 is running
...
```

Because each thread runs the same busy-wait workload three times, the output order helps reveal how the scheduler chooses CPU time among threads under different policy and priority settings.

## Implementation Highlights

### 1. Explicit scheduling attributes
Each thread is created with:

- `PTHREAD_EXPLICIT_SCHED`
- `pthread_attr_setschedpolicy()`
- `pthread_attr_setschedparam()`

This ensures the requested scheduling policy and priority are applied directly to each worker thread.

### 2. CPU affinity
The process and each worker thread are pinned to **CPU 0** using:

- `sched_setaffinity()`
- `pthread_setaffinity_np()`

This reduces interference from CPU migration and makes scheduling behavior easier to analyze.

### 3. Barrier synchronization
A `pthread_barrier_t` is used so that all worker threads begin their workload at nearly the same time, improving fairness in scheduling observation.

### 4. Busy waiting instead of sleep
The project uses a custom `busy_wait()` function based on `clock_gettime(CLOCK_MONOTONIC, ...)` instead of `sleep()`, so each thread continuously occupies CPU time and exposes scheduler behavior more clearly.

## Notes

- Running with `SCHED_FIFO` usually requires elevated privileges.
- If real-time scheduling permissions are unavailable, `pthread_create()` may fail.
- This project is intended for scheduler behavior observation, not for production use.

## Skills Shown

- Linux systems programming
- POSIX threads (`pthread`)
- Thread scheduling policies and priorities
- CPU affinity control
- Command-line parsing in C
- Cross-compilation for RISC-V
