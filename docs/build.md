# Build and test the boot manager

Use a Linux host with Git, Python 3, GNU Make, Clang/LLVM with AArch64 support, Device Tree Compiler, and QEMU system emulation for AArch64. The menu test also needs matching GRUB host tools and ARM64 EFI modules. The verified GRUB version was 2.16-1.

## Prepare Project Mu

Use the Xiaomi 14T port as the dependency checkout. The build scripts verify the pinned commits listed in [THIRD_PARTY.md](../THIRD_PARTY.md).

```sh
mkdir -p build
git clone https://github.com/soundrust5/Port-woa-uefi-Xiaomi-14T.git build/xiaomi-14t
git -C build/xiaomi-14t checkout 888cc275616fe60ce9f9a62608563a63b340d4e3
git -C build/xiaomi-14t submodule update --init mu/Mu_Basecore mu/Common/Mu mu/Common/Mu_OEM_Sample
git -C build/xiaomi-14t/mu/Mu_Basecore submodule update --init

python3 -m venv .venv
. .venv/bin/activate
python3 -m pip install -r build/xiaomi-14t/mu/pip-requirements.txt
make -C build/xiaomi-14t/mu/Mu_Basecore/BaseTools -j8 EXTRA_OPTFLAGS=-Wno-error
```

Keep the dependency checkout outside this repository or under the ignored `build/` directory.

## Run the embedded GRUB menu

```sh
mkdir -p build
uefi/build-grub.sh /path/to/arm64-efi build/grub.efi
uefi/build-firmware.sh /path/to/xiaomi-14t build/mu qemu-grub build/grub.efi
uefi/pack-qemu.sh qemu-grub build/mu/Build/TB375FC/DEBUG_CLANGPDB/FV/TB375FC.fd build/qemu-grub
uefi/test-qemu.sh build/qemu-grub '' grub
```

The test supplies a synthetic LK device tree and checks DXE Boot Services, framebuffer readback, GRUB menu output, and the controlled reset. Use a new output directory when running the packaging step again.

## Build the three-entry tablet menu

Copy `uefi/grub-boot-manager.cfg.example` to an ignored `*.local.cfg`
and fill in the filesystem UUID of the existing ext4 payload volume
as reported by `blkid`. The menu uses the standard GRUB text console
through the tablet's EFI framebuffer. It needs no external theme or font.

```sh
uefi/build-grub.sh /path/to/arm64-efi build/manager.efi build/menu.local.cfg
uefi/build-firmware.sh /path/to/xiaomi-14t build/tablet-mu tablet-boot-manager build/manager.efi
uefi/pack-qemu.sh tablet-boot-manager build/tablet-mu/Build/TB375FC/DEBUG_CLANGPDB/FV/TB375FC.fd build/tablet
```

Continue with [Preparing the payloads, signing, and installing on the
tablet](install.md) once the LK `Image` is built.

To honor Android recovery and Fastbootd reboot requests, build the menu and the
firmware with the reboot dispatch option. The firmware reads `misc` from the UFS
GPT and selects the `OrangeFox Recovery` entry immediately for those requests.
OrangeFox receives the original BCB arguments.

```sh
uefi/build-grub.sh /path/to/arm64-efi build/manager.efi build/menu.local.cfg reboot-dispatch
uefi/build-firmware.sh /path/to/xiaomi-14t build/tablet-mu tablet-boot-manager \
    build/manager.efi reboot-dispatch
```

## Build the large menu

This is the menu in use on the tablet. The image only carries a loader and a
backup copy of the entries; the menu itself is read from the ext4 volume.
See [the menu](menu.md). The font is any monospaced TrueType font.

```sh
uefi/build-menu.sh /path/to/arm64-efi build/menu.efi FILESYSTEM_UUID \
    /path/to/DejaVuSansMono.ttf
uefi/build-firmware.sh /path/to/xiaomi-14t build/tablet-mu tablet-boot-manager \
    build/menu.efi reboot-dispatch
```

## Run the emulated UFS test

This test needs an AArch64 QEMU UEFI image, QEMU with UFS device emulation, and an `sfdisk` version with `--sector-size` support.

```sh
uefi/build-storage-qemu.sh /path/to/xiaomi-14t build/storage-mu
uefi/test-storage-qemu.sh build/storage-mu build/storage /path/to/QEMU_EFI.fd
```

EFI Shell enumerates the emulated UFS LUN 2, reads its GPT and a marker at LBA 8, then checks that the backing image retained its SHA-256. This test uses the PCI UFS stack. The native MediaTek controller path is covered by the [hardware bring-up record](bring-up.md).
