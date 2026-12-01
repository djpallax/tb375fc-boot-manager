#!/usr/bin/env bash
# SPDX-License-Identifier: BSD-2-Clause-Patent
# Read a GPT and a known sector on an emulated UFS LUN from stock EFI Shell.
set -euo pipefail
build=$(realpath "${1:?output of build-storage-qemu.sh}")
out=$(realpath -m "${2:?new test directory}")
firmware=$(realpath "${3:-/usr/share/edk2/aarch64/QEMU_EFI.fd}")
shell="$build/Build/Shell/RELEASE_CLANGPDB/AARCH64/Shell_EA4BB293-2D7F-4456-A681-1F22F42CD0BC.efi"
drivers="$build/Build/TB375FCStorageEmulator/RELEASE_CLANGPDB/AARCH64"

mkdir "$out"
cd "$out"
mkdir -p boot/EFI/BOOT
cp "$shell" boot/EFI/BOOT/BOOTAA64.EFI
for driver in UfsPciHcDxe UfsPassThruDxe ScsiBus ScsiDisk; do
    cp "$drivers/$driver.efi" boot/
done
cat > boot/startup.nsh <<'NSH'
@echo -off
load -nc fs0:\UfsPciHcDxe.efi
load -nc fs0:\UfsPassThruDxe.efi
load -nc fs0:\ScsiBus.efi
load -nc fs0:\ScsiDisk.efi
connect -r
map -r
dblk blk0 1 1
dblk blk1 1 1
dblk blk2 1 1
dblk blk3 1 1
dblk blk4 1 1
dblk blk5 1 1
dblk blk0 8 1
dblk blk1 8 1
dblk blk2 8 1
dblk blk3 8 1
dblk blk4 8 1
dblk blk5 8 1
reset -s
NSH
truncate -s 16M ufs.img
truncate -s 16M lun0.img
truncate -s 16M lun1.img
sfdisk --quiet --sector-size 4096 ufs.img <<'GPT'
label: gpt
unit: sectors

start=256, size=512, type=c12a7328-f81f-11d2-ba4b-00a0c93ec93b, name="TB375FC fixture"
GPT
printf 'TB375FC_UFS_READ' | dd of=ufs.img bs=4096 seek=8 conv=notrunc status=none
sha256sum ufs.img > ufs.img.sha256

timeout 40 qemu-system-aarch64 -machine virt -cpu cortex-a57 -m 512 -display none \
    -serial stdio -monitor none -bios "$firmware" \
    -drive if=none,id=boot,file=fat:boot,format=raw,readonly=on \
    -device virtio-blk-pci,drive=boot \
    -device ufs,id=ufs0 \
    -drive if=none,id=lun0,file=lun0.img,format=raw,readonly=on \
    -device ufs-lu,bus=ufs0,lun=0,drive=lun0 \
    -drive if=none,id=lun1,file=lun1.img,format=raw,readonly=on \
    -device ufs-lu,bus=ufs0,lun=1,drive=lun1 \
    -drive if=none,id=lun2,file=ufs.img,format=raw,readonly=on \
    -device ufs-lu,bus=ufs0,lun=2,drive=lun2 > shell.log 2>&1
grep -F 'EFI PART' shell.log
grep -F 'TB375FC_UFS_READ' shell.log
grep -F 'UFS(0x0,0x2)/HD(1,GPT,' shell.log
sha256sum -c ufs.img.sha256
