![Linux Systems Lab — system calls, thread scheduling and a kernel driver in C on RISC-V Linux under QEMU](docs/cover.png)

<p align="center">
  <a href="#run-the-labs"><strong>Run the labs</strong></a> &nbsp;·&nbsp;
  <a href="riscv-kernel-syscalls/">System calls</a> &nbsp;·&nbsp;
  <a href="linux-thread-scheduling-demo/">Thread scheduling</a> &nbsp;·&nbsp;
  <a href="kfetch-kernel-module/">Kfetch driver</a>
</p>

## What gets the CPU?

Three workers share one virtual CPU. Each worker busy-waits for **25 ms** of wall time per round, for three rounds. Only the scheduling policies and priorities change between runs.

- **All NORMAL** · The workers split the CPU almost evenly, using **26.37–27.23 ms** each across three rounds.
- **Mixed FIFO** · T2 runs at priority 20, then T1 at 10. Both finish before T0 starts its first recorded interval at **151.31 ms**.

![Measured elapsed intervals and CPU time for three normal workers and a mixed FIFO run.](docs/scheduler.svg)

The bars in this [recorded run](docs/guest.txt) include time off CPU. The totals on the right count only execution time.

### Inspect a recording

Run `make report` and open `build/example/scheduler.html` in a modern browser. The report works offline. To compare your own recordings, pass the CSVs in the order you want to see them.

```sh
python3 tools/trace.py first.csv second.csv -o build/compare.svg --html build/compare.html
```

Each run has its own time origin. The chart shares one scale across runs and marks very short intervals with a hairline. Select **Exact ns** for the recorded values, including intervals shorter than a microsecond.

Select **By start time** to follow each run in timestamp order without losing your selection. In the recorded mixed run, step forward from T2’s third round to see T1 take over. T0 starts only after all six FIFO intervals.

| Control | Action |
| --- | --- |
| Click a bar or use the two buttons | Inspect a round and see its run number and logical CPU |
| Focus the chart and press ← or → | Step in worker order or by start time within each run |
| ↑ or ↓ | Compare the same round across workers and runs |
| Home or End | Jump to the first or last interval |

## Three interfaces to Linux

| Interface | Implementation | Verification |
| --- | --- | --- |
| [RISC-V system calls](riscv-kernel-syscalls/README.md) | Reverse raw bytes in place with `revstr`. Share a bounded, mutex-protected list with `tempbuf`. | Embedded zeros, short buffers, duplicate keys, capacity and concurrent processes |
| [POSIX threads](linux-thread-scheduling-demo/README.md) | Pin workers to one allowed CPU, synchronize startup and record both clocks outside the output path. | Invalid options, restricted CPU affinity, partial startup failure and trace consistency |
| [Kfetch kernel module](kfetch-kernel-module/README.md) | Expose a six-field system report through `/dev/kfetch`. Each reader keeps a stable snapshot. | All 64 masks, short reads, shared cursors, invalid writes and module unload |

## Run the labs

### Native checks

Use Linux with GCC, Make, Git and Python 3. These commands run without elevated privileges.

```sh
make check    # Native tests, no custom kernel required
make trace    # Measure local NORMAL workers and write build/native.html
make report   # Rebuild the published comparison from the recorded guest output
```

### Full RISC-V run

Install the [RV64 build prerequisites](docs/reproduction.md#build-prerequisites), then build the patched kernel and boot a disposable guest.

```sh
make qemu
```

The [guest test runner](guest/init.c) checks the system calls, loads Kfetch and runs the scheduling experiment inside the VM. The guest uses no network, shared disk or host kernel module.

A successful run prints `OSLAB PASS` and verifies **18 recorded intervals**. The new trace report is saved to `build/scheduler.html`.

> [!IMPORTANT]
> System call numbers 451 and 452 belong to the patched Linux 6.1 guest ABI. Keep the custom calls and shared buffer inside the lab.

[Build and verification guide](docs/reproduction.md) · [Guest transcript](docs/guest.txt) · [CI workflow](.github/workflows/labs.yml)
