# Building and verifying the labs

[Overview](../README.md) · [Guest runner](../guest/init.c) · [Build script](../tools/qemu.sh) · [Recorded run](guest.txt)

## Build prerequisites

The CI environment is Ubuntu 24.04 on x86-64. Use a Linux filesystem and a checkout path without spaces for Kbuild. The build itself runs as a normal user. The following package installation is for a disposable development environment.

```sh
sudo apt-get update
sudo apt-get install --no-install-recommends \
  bc bison build-essential curl flex gcc-riscv64-linux-gnu git \
  libc6-dev-riscv64-cross libelf-dev libssl-dev opensbi patch python3 \
  qemu-system-data qemu-system-misc xz-utils
```

The recorded run used GCC 13.2.0 for RV64 userspace and kernel, Linux 6.1.0-oslab and QEMU 10.2.1 with software emulation. Each test VM has one CPU and 256 MiB of RAM. Scheduling times depend on the guest, host and workload.

## Choose a workflow

| Command from repository root | Result |
| --- | --- |
| `make` | Build the native scheduler and Kfetch CLI. |
| `make check` | Run the native scheduler tests, renderer tests, command-line checks, syscall guest guard and trace validation. The full kernel is unnecessary. |
| `make trace` | Measure native NORMAL workers and write `build/native.csv`, `.svg` and `.html`. |
| `make report` | Reprocess the saved guest transcript into `build/example/`. No VM or network is needed. |
| `make qemu JOBS=4` | Download and verify Linux, apply the patches, cross-compile, boot the VM and validate both traces. |
| `make clean` | Remove compiled lab targets and native trace output. Keep the kernel cache and guest recordings. |

### Inside the VM

1. [The build script](../tools/qemu.sh) checks the static RV64 runtime and pins the [kernel.org Linux 6.1 archive](https://cdn.kernel.org/pub/linux/kernel/v6.x/linux-6.1.tar.xz) to its [SHA-256 digest](https://cdn.kernel.org/pub/linux/kernel/v6.x/sha256sums.asc). It applies the four patches in order with zero fuzz. The source, configuration, patches and toolchain version determine the kernel build directory.
2. The [small guest configuration](../riscv-kernel-syscalls/config/guest.config) enables the serial console, initramfs, threading and loadable modules. The [original course configuration](../riscv-kernel-syscalls/config/riscv-qemu-linux-6.1.config) is retained separately.
3. Kbuild compiles the [external module](https://docs.kernel.org/6.1/kbuild/modules.html) against the guest's own build tree. The kernel's `gen_init_cpio` packages the [manifest](../guest/initramfs.list) and static test executables without mounting a disk image.
4. [QEMU virt](https://www.qemu.org/docs/master/system/riscv/virt.html) boots without a graphical display, network adapter or host directory mount. The test runner checks its PID, architecture and kernel release, then runs the syscall suite, loads and tests Kfetch, unloads it, and runs the two scheduling cases.
5. The serial validator requires ordered success markers, correct worker policies and priorities, one CPU per run, and three nonoverlapping rounds per worker. It rejects incomplete output or a kernel panic. It does not require a particular interleaving between different workers.

Each boot starts with an empty list and a fresh device mask. A timeout or missing completion marker makes the command fail. Inspect `build/console.log` for details.

### Reading a trace

`start_ns` and `end_ns` measure monotonic time from the common start gate. `cpu_ns` measures time charged to the thread during that interval. A thread can be descheduled while its elapsed-time deadline continues to advance. Comparing totals between the two runs therefore does **not** measure throughput at a fixed amount of CPU work.

Use the [trace renderer](../tools/trace.py) with one or more recordings. Choose a block in the HTML report to see the start time, duration and thread CPU use. Arrow keys move between blocks.

```sh
make report
python3 tools/trace.py build/example/normal.csv build/example/mixed.csv \
  -o build/compare.svg --html build/compare.html
cmp docs/scheduler.svg build/compare.svg
```

The saved [guest transcript](guest.txt) starts at the guest identification line. The firmware banner and host build paths are omitted. Keep a new run's CSVs separate from the example when comparing results.

The exporter creates missing output directories. It rejects paths that collide with an input or another output, including the automatic `normal.csv` and `mixed.csv` from `--guest-log`. It stages every file before replacing previous reports. Each replacement is atomic individually. Use a fresh directory to keep older runs.

## Troubleshooting

| Symptom | Check |
| --- | --- |
| Static runtime needs RVV | Use the Ubuntu 24.04 RV64GC toolchain and matching static libc. [Ubuntu changed its RISC-V baseline](https://documentation.ubuntu.com/release-notes/26.04/summary-for-lts-users/). Changing compiler flags alone may leave vector instructions inside libc. |
| OpenSBI firmware missing | Check the QEMU firmware packages or set `QEMU_BIOS` to the absolute path of a compatible RV64 `fw_dynamic.bin`. |
| Kernel version mismatch | Use the provided kernel and `-oslab` suffix. A kernel already built with this patch series and configuration can be selected via `OSLAB_KERNEL_DIR` pointing to its output directory. |
| RISC-V module relocation error | Rebuild the module with its [Makefile](../kfetch-kernel-module/Makefile). It disables generation of unsupported unwind-table relocations on this target. |
| FIFO permission denied on the host | Run `make trace` for the unprivileged case and `make qemu` for the mixed case. |

The guest has one shared teaching buffer. Its resource caps and mutex protect bounds and consistency. The exercise does not provide isolation between guest processes.
