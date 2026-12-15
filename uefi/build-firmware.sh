#!/usr/bin/env bash
# Build the diagnostic firmware volume from the pinned Xiaomi donor source.
set -eo pipefail

donor=$(realpath "${1:?Xiaomi 14T checkout}")
work=$(realpath -m "${2:?separate build directory}")
target=${3:-tablet}
uart_loopback=0
grub_stage=0
ufs_read=0
ufs_block=0
kernel_load=0
arch_boot=0
buttons=0
direct=0
reboot_dispatch=0
case "$target" in
    tablet) emulator=0; ufs_snapshot=0 ;;
    tablet-ufs) emulator=0; ufs_snapshot=1 ;;
    tablet-ufs-read) emulator=0; ufs_snapshot=1; ufs_read=1 ;;
    tablet-uart) emulator=0; ufs_snapshot=0; uart_loopback=1 ;;
    tablet-grub) emulator=0; ufs_snapshot=1; grub_stage=1 ;;
    tablet-grub-buttons) emulator=0; ufs_snapshot=0; grub_stage=1; buttons=1 ;;
    tablet-grub-ufs-read) emulator=0; ufs_snapshot=1; grub_stage=1; ufs_read=1 ;;
    tablet-grub-ufs-block) emulator=0; ufs_snapshot=1; grub_stage=1; ufs_read=1; ufs_block=1 ;;
    tablet-grub-ufs-load) emulator=0; ufs_snapshot=1; grub_stage=1; ufs_read=1; ufs_block=1; kernel_load=1 ;;
    tablet-grub-arch) emulator=0; ufs_snapshot=1; grub_stage=1; ufs_read=1; ufs_block=1; kernel_load=1; arch_boot=1 ;;
    tablet-boot-manager) emulator=0; ufs_snapshot=1; grub_stage=1; ufs_read=1; ufs_block=1; kernel_load=1; arch_boot=1; buttons=1; direct=1 ;;
    qemu-grub) emulator=1; ufs_snapshot=0; grub_stage=1 ;;
    qemu) emulator=1; ufs_snapshot=0 ;;
    *) echo "Unknown build profile" >&2; exit 2 ;;
esac
pkg=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
expected=888cc275616fe60ce9f9a62608563a63b340d4e3
test "$(git -C "$donor" rev-parse HEAD)" = "$expected"
test "$(git -C "$donor/mu/Mu_Basecore" rev-parse HEAD)" = 7e2a44a7129856365a8d71eff83de38877b47e66
test "$(git -C "$donor/mu/Common/Mu" rev-parse HEAD)" = d491bf02de6974425e247e4b7d33a99b6d66d225
test "$(git -C "$donor/mu/Common/Mu_OEM_Sample" rev-parse HEAD)" = 841317731fb907cd366222d831a96ab0974b4101
mu="$donor/mu"
mkdir -p "$work/Conf"
if [[ $grub_stage = 1 ]]; then
    grub=$(realpath "${4:?built arm64 grub.efi}")
    grub-file --is-arm64-efi "$grub"
    cp -- "$grub" "$work/grub.efi"
fi
if [[ $# -ge 5 ]]; then
    [[ $# == 5 && $target == tablet-boot-manager && $5 == reboot-dispatch ]]
    grep -aFxq 'set tb375fc_bcb_recovery=0' "$work/grub.efi"
    reboot_dispatch=1
fi
cd "$work"
export WORKSPACE="$work"
export EDK_TOOLS_PATH="$mu/Mu_Basecore/BaseTools"
export PACKAGES_PATH="$pkg:$mu/Common/Mu:$mu/Common/Mu_OEM_Sample:$mu/Mu_Basecore:$mu/Silicon/Silicium:$mu/Silicon/MediaTek"
export PYTHON_COMMAND=python3
export CLANGPDB_AARCH64_PREFIX="$(dirname "$(command -v clang)")/"
export RECONFIG=FALSE
# The Mu build environment reads shell variables that can be unset.
source "$EDK_TOOLS_PATH/BuildEnv"
build -p TB375FCPkg/TB375FC.dsc -a AARCH64 -b DEBUG -t CLANGPDB -n "${BUILD_JOBS:-8}" \
    -D TB375FC_QEMU="$emulator" -D TB375FC_UFS_SNAPSHOT="$ufs_snapshot" -D TB375FC_UFS_READ="$ufs_read" -D TB375FC_UFS_BLOCK="$ufs_block" \
    -D TB375FC_UART_LOOPBACK="$uart_loopback" -D TB375FC_GRUB="$grub_stage" -D TB375FC_KERNEL_LOAD="$kernel_load" -D TB375FC_ARCH_BOOT="$arch_boot" \
    -D TB375FC_BUTTONS="$buttons" -D TB375FC_DIRECT="$direct" -D TB375FC_REBOOT_DISPATCH="$reboot_dispatch" \
    -D ENABLE_SECUREBOOT=0 -D DEVICE_MODEL=0 \
    -D MEMORY_PROTECTION=FALSE -D SHIP_MODE=FALSE
printf '%s\n' "$target" > "$work/Build/TB375FC/DEBUG_CLANGPDB/FV/tb375fc-build-target"
