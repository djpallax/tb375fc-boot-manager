#!/usr/bin/env bash
# SPDX-License-Identifier: BSD-2-Clause-Patent
# Construct the RAM image used by the QEMU test.
set -euo pipefail
target=${1:?build profile}
volume=$(realpath "${2:?built TB375FC.fd}")
out=$(realpath -m "${3:?new output directory}")
pkg=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
case "$target" in
    qemu) grub=0 ;;
    qemu-grub) grub=1 ;;
    *) echo "Expected qemu or qemu-grub" >&2; exit 2 ;;
esac
test "$(cat "$(dirname "$volume")/tb375fc-build-target")" = "$target"
mkdir "$out"
clang --target=aarch64-none-elf -c -DTB375FC_GRUB="$grub" "$pkg/entry.S" -o "$out/entry.o"
ld.lld -Ttext=0x40000000 --build-id=none "$out/entry.o" -o "$out/entry.elf"
llvm-objcopy -O binary --only-section=.text "$out/entry.elf" "$out/entry.bin"
python3 "$pkg/pack-image.py" "$out/entry.bin" "$volume" "$out/Image"
