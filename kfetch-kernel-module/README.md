# KFetch Kernel Module

A Linux kernel module that provides a lightweight `neofetch`-style system summary through a custom character device.

This project creates `/dev/kfetch`. Reading from the device returns an ASCII logo together with selected system information such as kernel release, CPU architecture, CPU count, memory usage, uptime, and number of running processes. Writing to the device updates a bitmask that controls which fields are displayed.

## Folder Structure

```text
03-kfetch-kernel-module/
├── kfetch_mod.c
├── Makefile
└── README.md
```

## Features

- Implements a custom Linux kernel module in C
- Registers a character device at `/dev/kfetch`
- Exposes runtime system information through kernel-space file operations
- Supports selective output through a writable bitmask
- Protects shared state with a mutex for concurrent access
- Formats output with an ASCII logo and aligned text layout

## Reported Information

The module can display the following fields:

- Kernel release
- CPU model / architecture
- Number of CPUs
- Memory usage
- Uptime
- Number of running processes

## Bitmask Flags

```c
#define KFETCH_RELEASE   (1 << 0)
#define KFETCH_NUM_CPUS  (1 << 1)
#define KFETCH_CPU_MODEL (1 << 2)
#define KFETCH_MEM       (1 << 3)
#define KFETCH_UPTIME    (1 << 4)
#define KFETCH_NUM_PROCS (1 << 5)
#define KFETCH_FULL_INFO ((1 << 6) - 1)
```

Examples:

- `KFETCH_RELEASE | KFETCH_MEM` shows only kernel release and memory information
- `KFETCH_FULL_INFO` shows all supported fields

## How It Works

### Read Path

When a user reads `/dev/kfetch`, the module:

- snapshots the current display mask
- collects system information inside the kernel
- builds a formatted output buffer
- returns the result to user space

### Write Path

When a user writes to `/dev/kfetch`, the module:

- expects exactly one integer value
- validates the incoming mask
- updates the global display configuration

The write interface expects a binary integer, not a plain text string.

## Build

The provided `Makefile` builds the module against an external Linux kernel tree.

```bash
make
```

Default build variables:

```make
ARCH ?= riscv
CROSS_COMPILE ?= riscv64-linux-gnu-
KDIR ?= $(PWD)/../linux-v6.8-devkit
```

You can override them if needed:

```bash
make ARCH=riscv CROSS_COMPILE=riscv64-linux-gnu- KDIR=/path/to/linux-tree
```

## Load and Test

Insert the module:

```bash
sudo insmod kfetch_mod.ko
```

Check that the device exists:

```bash
ls -l /dev/kfetch
```

Read the default output:

```bash
cat /dev/kfetch
```

Remove the module:

```bash
sudo rmmod kfetch_mod
```

## Example: Update the Display Mask

Because the module expects a raw integer, a small helper program or a binary write method is needed.

Example using Python:

```bash
python3 - <<'PY'
import struct
with open('/dev/kfetch', 'wb') as f:
    f.write(struct.pack('i', 0b001001))
PY
```

Then read again:

```bash
cat /dev/kfetch
```

## Implementation Highlights

- Uses `alloc_chrdev_region`, `cdev_add`, `class_create`, and `device_create` to register the device
- Uses `si_meminfo`, `ktime_get_boottime_ts64`, `num_online_cpus`, and process iteration to collect runtime system data
- Uses a mutex to protect the global mask shared by concurrent readers and writers
- Rejects malformed writes and unknown bit settings defensively

## Learning Goals

This project demonstrates:

- Linux kernel module development
- character device registration and file operations
- kernel/user space data transfer
- synchronization with mutexes
- collecting runtime system information inside the kernel

## Notes

- This repository includes only the source files and README.
- The original course report is intentionally not included.
