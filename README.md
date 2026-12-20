# Linux Operating Systems Lab

**Two system calls, a scheduler experiment and a character device, tested together on RISC-V Linux.** A single command builds the kernel, boots a disposable QEMU guest and checks all three projects.

[System calls](riscv-kernel-syscalls/) · [Thread scheduling](linux-thread-scheduling-demo/) · [Kfetch driver](kfetch-kernel-module/) · [Run the labs](#run-the-labs)

## What gets the CPU?

Three workers share one virtual CPU. Each worker busy-waits for **25 ms of elapsed time** per round, three times. The two runs below use the same program and change only the scheduling policies and priorities.

![Measured elapsed intervals and CPU time for three normal workers and a mixed FIFO run.](docs/scheduler.svg)

In this [recorded run](docs/guest.txt), the three normal workers each used about **27 ms of CPU time** across their three rounds. With FIFO priorities 20 and 10, T2 and T1 finished before T0 began its first round at **151.31 ms**. The bars include time spent off CPU. Their overlap shows why elapsed time and CPU time answer different questions.

Run `make report` to explore each interval in `build/example/scheduler.html`. It works offline with Python 3 and a browser.

## Three interfaces to Linux

| Project | Implementation | What the tests check |
| --- | --- | --- |
| [RISC-V system calls](riscv-kernel-syscalls/README.md) | Reverse raw bytes in place with `revstr`. Share a bounded, mutex-protected list with `tempbuf`. | Embedded zeros, short buffers, duplicate keys, capacity and concurrent processes |
| [POSIX threads](linux-thread-scheduling-demo/README.md) | Pin workers to one allowed CPU, synchronize startup and record both clocks outside the output path. | Invalid options, restricted CPU affinity, partial startup failure and trace consistency |
| [Kfetch kernel module](kfetch-kernel-module/README.md) | Expose a six-field system report through `/dev/kfetch`. Each reader keeps a stable snapshot. | All 64 masks, short reads, shared cursors, invalid writes and module unload |

## Run the labs

For a quick check on Linux, use GCC, Make, Git and Python 3. No elevated privileges are needed.

```sh
make check    # Native tests, no custom kernel required
make trace    # Measure local NORMAL workers and write build/native.html
make report   # Rebuild the published comparison from the recorded guest output
```

For the full exercise, install the [RV64 build prerequisites](docs/reproduction.md#build-prerequisites), then run `make qemu`. The [guest test runner](guest/init.c) loads Kfetch and runs both FIFO workers inside the VM. It uses no network, shared disk or host kernel module.

A successful run prints `OSLAB PASS` and verifies **18 recorded intervals**. The new trace report is saved to `build/scheduler.html`.

[Build and verification guide](docs/reproduction.md) · [Guest transcript](docs/guest.txt) · [CI workflow](.github/workflows/labs.yml)

> **Scope** · These are teaching exercises for a patched Linux 6.1 kernel. System call numbers 451 and 452 belong to this guest ABI. Keep the custom calls and shared buffer inside the lab.
