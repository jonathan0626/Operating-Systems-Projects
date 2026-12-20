# Kfetch · Linux character device

[Systems lab](../README.md) · [Driver](kfetch_mod.c) · [Binary interface](kfetch.h) · [Tests](kfetch_test.c)

Read `/dev/kfetch` to get one Linux system report. Write a four-byte mask to choose which fields appear. A reader can consume the report one byte at a time while another process changes the selection.

## Try it

From this directory, run the native checks without kernel headers, elevated privileges or an installed module.

```sh
make test
./kfetch_cli --help
```

The fixture test runs the [same formatter](kfetch_report.h) as the driver. It checks all 64 masks, field order, long UTS names and undersized output buffers. The CLI rejects malformed arguments before opening the device.

For a complete device test, run `make qemu` at the repository root. To use the [client](kfetch_cli.c) in a Linux guest where the module is already loaded, run these commands inside the guest.

```sh
./kfetch_cli          # Read the current selection
./kfetch_cli 0x09     # Select kernel release and memory
./kfetch_cli 63       # Restore all six fields
```

## Device contract

A write replaces the shared mask with **one native-endian unsigned 32-bit integer**. The default is 63. Mask 0 retains the logo, hostname and separator. An incorrect byte count or unknown bit returns `EINVAL`. An inaccessible input buffer returns `EFAULT`. Failed writes leave the selection unchanged.

| Display order | Flag | Value | Source |
| --- | --- | ---: | --- |
| Kernel | `KFETCH_RELEASE` | 1 | UTS release |
| CPU | `KFETCH_CPU_MODEL` | 4 | UTS architecture |
| CPUs | `KFETCH_NUM_CPUS` | 2 | Online / possible CPUs |
| Mem | `KFETCH_MEM` | 8 | Free / total RAM in MiB, displayed as MB for compatibility |
| Procs | `KFETCH_NUM_PROCS` | 32 | Process leaders counted under RCU |
| Uptime | `KFETCH_UPTIME` | 16 | Whole minutes since boot |

**Snapshot lifetime.** Each readable open owns a buffer and cursor. The first nonempty read samples the global mask once and formats the selected fields. Further reads consume those bytes until EOF. Reopen the device for fresh data. A zero-length read does not start the snapshot.

**Concurrency.** One mutex protects the cursor and report of each open file description. File descriptors shared through `dup` or `fork` share that cursor. Independent opens can proceed concurrently. An atomic mask update never changes an existing snapshot. Updating the mask and starting a new read are separate operations, so another writer can change the selection between them.

## Build against a kernel

```sh
make client                                  # Native userspace client
make module                                  # Running kernel's build directory
make module KDIR="$KERNEL_BUILD" ARCH=riscv CROSS_COMPILE=riscv64-linux-gnu-
make guest CROSS_COMPILE=riscv64-linux-gnu-
```

For cross-compilation, set `KERNEL_BUILD` to the built RISC-V kernel tree, including its configuration and `Module.symvers`. The driver handles both the [Linux 6.1](https://github.com/torvalds/linux/blob/v6.1/include/linux/device/class.h) and [Linux 6.4+](https://github.com/torvalds/linux/blob/v6.4/include/linux/device/class.h) forms of `class_create`.

| Artifact | Role |
| --- | --- |
| `kfetch_mod.ko` | External kernel module for the selected build |
| `kfetch_cli.riscv` | Static RISC-V client |
| `kfetch_test` | Static guest test for the actual device |

The guest test writes every legal mask, reads in chunks of 1–7 bytes, checks repeated EOF and invalid writes, then interleaves two opens with a duplicated descriptor. A successful run restores the full mask and prints `kfetch: PASS`.
