#!/usr/bin/env bash
# Build and boot only the course guest. No host module insertion or root disk.
set -euo pipefail
cd "$(dirname "$0")/.."
root=$PWD
lab=$root/riscv-kernel-syscalls
prefix=${CROSS_COMPILE:-riscv64-linux-gnu-}
jobs=${JOBS:-4}
build=$root/build
archive=$build/linux-6.1.tar.xz
sha=2ca1f17051a430f6fed1196e4952717507171acfd97d96577212502703b25deb
config=$lab/config/guest.config
patches=("$lab"/patches/*.patch)

fail() { echo "oslab: $*" >&2; exit 1; }
[[ $root != *[[:space:]]* ]] || fail 'Use a path without spaces for Linux Kbuild.'
[[ $jobs =~ ^[1-9][0-9]*$ ]] || fail 'JOBS must be a positive integer.'
[[ ${#patches[@]} == 4 ]] || fail 'Expected the four Linux 6.1 patches.'
for command in make "${prefix}gcc" "${prefix}readelf" qemu-system-riscv64 tar xz patch sha256sum timeout python3; do
    command -v "$command" >/dev/null || fail "Missing $command. See the build prerequisites."
done
stage=$build/guest
mkdir -p "$stage"

# Probe the actual statically linked libc before spending time on the kernel.
# Some recent distributions target RVV even inside the C runtime.
"${prefix}gcc" -std=c11 -O2 -Wall -Wextra -Werror -static guest/init.c -o "$stage/init"
attributes=$("${prefix}readelf" -A "$stage/init")
if [[ $attributes =~ _v[0-9] ]]; then
    fail 'This Linux 6.1 guest needs an RV64GC toolchain and static libc without RVV. See README.md.'
fi

prepare_kernel() {
    if [[ ! -f $archive ]]; then
        curl -fLsS --retry 3 https://cdn.kernel.org/pub/linux/kernel/v6.x/linux-6.1.tar.xz -o "$archive.part"
        echo "$sha  $archive.part" | sha256sum --check
        mv "$archive.part" "$archive"
    fi
    echo "$sha  $archive" | sha256sum --check

    # A changed source, patch, toolchain version or config gets a fresh tree.
    local key dir tmp
    key=$({ sha256sum "$archive" "$config" "${patches[@]}"; "${prefix}gcc" --version; } |
        sha256sum | cut -c1-16)
    dir=$build/rv64-$key
    if [[ ! -d $dir ]]; then
        tmp=$(mktemp -d "$build/unpack.XXXXXXXX")
        tar -xJf "$archive" -C "$tmp"
        for part in "${patches[@]}"; do
            patch --batch --forward --fuzz=0 -s -d "$tmp/linux-6.1" -p1 < "$part"
        done
        mv -T "$tmp" "$dir"
    fi
    obj=$dir/out
    local cmd=(make -C "$dir/linux-6.1" O="$obj" ARCH=riscv CROSS_COMPILE="$prefix" LOCALVERSION=)
    if [[ ! -s "$obj/.config" ]]; then
        "${cmd[@]}" KCONFIG_ALLCONFIG="$config" allnoconfig
    fi
    "${cmd[@]}" -j"$jobs" Image modules
}

# Optionally reuse a previously built lab kernel for faster guest iteration.
if [[ -n ${OSLAB_KERNEL_DIR:-} ]]; then
    obj=$(cd "$OSLAB_KERNEL_DIR" && pwd)
else
    prepare_kernel
fi
[[ $(cat "$obj/include/config/kernel.release") == 6.1.0-oslab ]] || fail 'Unexpected kernel release.'
[[ -s $obj/Module.symvers && -x $obj/usr/gen_init_cpio ]] || fail 'Incomplete kernel build.'

make -B -C linux-thread-scheduling-demo riscv CROSS_COMPILE="$prefix"
make -B -C riscv-kernel-syscalls guest CROSS_COMPILE="$prefix"
make -B -C kfetch-kernel-module guest CROSS_COMPILE="$prefix"
make -C kfetch-kernel-module module ARCH=riscv CROSS_COMPILE="$prefix" KDIR="$obj"

cp riscv-kernel-syscalls/syscall_test linux-thread-scheduling-demo/sched_demo.riscv \
    kfetch-kernel-module/{kfetch_mod.ko,kfetch_test,kfetch_cli.riscv} "$stage/"
(cd "$stage" && "$obj/usr/gen_init_cpio" "$root/guest/initramfs.list") > "$build/guest.cpio"

# Use software emulation and one virtual CPU. A normal QEMU exit is not a
# sufficient test result, so validate the guest transcript and both traces.
timeout -k 5s 90s qemu-system-riscv64 \
    -machine virt -accel tcg -smp 1 -m 256M -bios "${QEMU_BIOS:-default}" \
    -display none -monitor none -serial stdio -nic none -no-reboot \
    -kernel "$obj/arch/riscv/boot/Image" -initrd "$build/guest.cpio" \
    -append 'console=ttyS0 panic=1 oops=panic loglevel=3' </dev/null |
    tee "$build/console.log"
python3 tools/trace.py --guest-log "$build/console.log" -o "$build/scheduler.svg" --html "$build/scheduler.html"
