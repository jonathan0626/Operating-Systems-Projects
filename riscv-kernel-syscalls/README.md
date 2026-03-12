# Project 01 — RISC-V Custom Linux Kernel & System Calls

This folder contains the first mini project in my Operating Systems repository. The project focuses on building a custom Linux kernel for **RISC-V**, booting it with **QEMU**, and extending the kernel by implementing two custom system calls:

- `revstr` — reverse a user-provided string in place
- `tempbuf` — maintain a kernel-side temporary buffer list with `ADD`, `REMOVE`, and `PRINT` modes

## Project Goals

- Compile a custom Linux **v6.1** kernel for the **RISC-V** architecture
- Set a custom kernel local version for verification
- Add new system call definitions and hook them into the kernel
- Implement kernel-side logic safely using user-kernel memory copy APIs
- Boot the modified kernel with QEMU and validate the behavior with user-space tests

## Key Features

### 1. Custom Linux Kernel Build
- Built a modified Linux `v6.1` kernel with the `riscv64-linux-gnu-` cross-compilation toolchain
- Configured the kernel for the **RISC-V** architecture
- Set a custom kernel local version for verification
- Booted the kernel with **QEMU** using a minimal `initramfs`

### 2. `revstr` System Call
- Prototype:
  ```c
  long sys_revstr(char __user *buf, size_t len)
  ```
- Copies `len` bytes from user space into kernel space
- Reverses the byte sequence in place
- Copies the reversed result back to user space
- Logs both the original and reversed strings with `printk`
- Returns `0` on success

### 3. `tempbuf` System Call
- Prototype:
  ```c
  long sys_tempbuf(int mode, void __user *data, size_t size)
  ```
- Supports three modes:
  - `ADD` — append a byte string into a kernel-managed linked list
  - `REMOVE` — remove the first matching entry from the list
  - `PRINT` — concatenate all stored entries and copy the result back to user space
- Uses a kernel linked list and mutex for shared access protection
- Uses `copy_from_user` and `copy_to_user` for safe user-kernel data transfer

## System Call Integration

The kernel was modified in four main places:

1. **Kernel Makefile**  
   Adds the new syscall object files into the kernel build.

2. **`include/linux/syscalls.h`**  
   Declares the prototypes for:
   - `sys_revstr`
   - `sys_tempbuf`

3. **`include/uapi/asm-generic/unistd.h`**  
   Assigns syscall numbers:
   - `__NR_revstr = 451`
   - `__NR_tempbuf = 452`

4. **Kernel source files**  
   Implements:
   - `kernel/revstr_syscall.c`
   - `kernel/tempbuf_syscall.c`

## Suggested Folder Structure

```text
01-riscv-kernel-syscalls/
├── README.md
├── patches/
│   ├── 0001-Modify-Makefile.patch
│   ├── 0002-Add-the-revstr-syscall-definition.patch
│   ├── 0003-Implement-revstr-syscall.patch
│   └── 0004-Implement-tempbuf-syscall.patch
└── config/
    └── riscv-qemu-linux-6.1.config
```

## Why the config file is included

The kernel config is included because it improves reproducibility. It documents the exact build setup used for this project and makes it easier to rebuild the same RISC-V kernel environment later.

## Build Workflow

### 1. Clone Linux v6.1
```bash
git clone https://github.com/torvalds/linux --branch v6.1 --depth 1
cd linux
```

### 2. Apply the saved configuration
```bash
cp path/to/riscv-qemu-linux-6.1.config .config
make ARCH=riscv CROSS_COMPILE=riscv64-linux-gnu- olddefconfig
```

### 3. Apply project patches
```bash
git apply path/to/patches/0001-Modify-Makefile.patch
git apply path/to/patches/0002-Add-the-revstr-syscall-definition.patch
git apply path/to/patches/0003-Implement-revstr-syscall.patch
git apply path/to/patches/0004-Implement-tempbuf-syscall.patch
```

### 4. Build the kernel
```bash
make -j$(nproc) ARCH=riscv CROSS_COMPILE=riscv64-linux-gnu-
```

### 5. Boot with QEMU
```bash
qemu-system-riscv64 -nographic -machine virt \
  -kernel arch/riscv/boot/Image \
  -initrd initramfs.cpio.gz \
  -append "console=ttyS0 loglevel=3"
```

## Testing Approach

The modified kernel was validated using statically linked user-space test programs for:

- `revstr`
- `tempbuf`

The programs were packed into the `initramfs`, executed inside QEMU, and verified through:

- return values
- output buffers
- kernel logs from `dmesg`

Static linking was required because the minimal `initramfs` environment does not provide the dynamic loader or shared libraries.

## Patch Summary

- **Patch 1** — add `revstr_syscall.o` and `tempbuf_syscall.o` to the kernel build
- **Patch 2** — declare syscall prototypes and assign syscall numbers
- **Patch 3** — implement `revstr`
- **Patch 4** — implement `tempbuf`

## What I Learned

- How to cross-compile a Linux kernel for **RISC-V**
- How Linux system calls are declared, numbered, and connected to kernel implementations
- How to safely transfer data between user space and kernel space
- How to manage kernel-side dynamic memory and linked-list structures
- Why static linking is necessary in minimal boot environments such as `initramfs`

## Notes

- This project was developed in a controlled build environment for reproducibility.
- RISC-V uses the `asm-generic` syscall list, so syscall numbering was added in `include/uapi/asm-generic/unistd.h`.
- The report is intentionally not included in this repository version to keep the project folder clean and focused on source-related materials.
