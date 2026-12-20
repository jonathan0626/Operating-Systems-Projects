# RISC-V system calls

**Linux 6.1 · RV64 · QEMU** &nbsp; [Patch series](patches/) · [Guest tests](tests/guest.c) · [All labs](../README.md)

`revstr` reverses a caller's bytes in place. `tempbuf` lets processes append, inspect and remove entries from one shared list. Both paths copy data across the user–kernel boundary without logging the payload.

> [!IMPORTANT]
> Use the isolated lab image. Numbers 451 and 452 are private to this patched kernel and can select unrelated calls elsewhere. Every process in the guest can read or change the list.

## Run the experiment

From the repository root, follow the [build prerequisites](../README.md) and run the checks on Linux.

```sh
make -C riscv-kernel-syscalls test    # Parse patches and check the guest guard
make qemu                            # Boot the patched kernel and run all labs
```

The [guest suite](tests/guest.c) expects an empty list on boot. It exercises embedded NULs, invalid addresses, duplicate removal, short reads, both size limits and four concurrent worker processes. Look for `PASS syscall suite` on the serial console.

To build just the static test executable, run `make -C riscv-kernel-syscalls guest CROSS_COMPILE=riscv64-linux-gnu-`. The binary exits with status 77 unless its architecture and kernel match `riscv64` and `6.1.0-oslab`.

## Call contract

| Call | Input | Success |
| --- | --- | --- |
| [`revstr`](patches/0003-Implement-revstr-syscall.patch) · 451 | Writable buffer and byte count, 1 B to 1 MiB | Reverses exactly that range and returns 0 |
| [`tempbuf`](patches/0004-Implement-tempbuf-syscall.patch) · 452 | Mode 1 · `ADD` | Appends 1–4,096 bytes and returns 0 |
| `tempbuf` · 452 | Mode 2 · `REMOVE` | Removes the first exact length and byte match and returns 0 |
| `tempbuf` · 452 | Mode 0 · `PRINT` | Returns bytes copied, excluding the final NUL |

`PRINT` joins entries in insertion order with a single space. It writes at most `size - 1` bytes, then a NUL. With entries `ab` and `xyz`, a five-byte buffer receives `ab x\0` and the call returns 4. Use the returned length for binary data.

**Errors.** The libc `syscall()` wrapper returns −1 and sets `errno`.

- `revstr` rejects a null pointer or invalid length with `EINVAL`. Either call can report `EFAULT` on a failed copy or `ENOMEM` on allocation failure.
- `tempbuf` reports `EFAULT` for a null pointer or zero size, `EINVAL` for an unknown mode and `E2BIG` for a key or entry over 4 KiB.
- A full 64-entry list returns `ENOSPC` on append. Removing a missing key yields `ENOENT`.

## Kernel integration

The [build patch](patches/0001-Modify-Makefile.patch) links both objects. The [ABI patch](patches/0002-Add-the-revstr-syscall-definition.patch) registers them in the generic syscall table. The [guest configuration](config/guest.config) selects the small QEMU kernel.

The list holds at most 256 KiB of payload. One mutex protects the list and its count. `PRINT` takes a bounded snapshot under that lock and releases it before writing to user memory, so a page fault cannot stall other list operations while the lock is held.
