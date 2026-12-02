# Install on the TB375FC

The tested unit has 12 GB of RAM, 256 GB of UFS, a working LineageOS
installation, OrangeFox in the vendor recovery ramdisk, and Arch on
an existing ext4 partition. GRUB and UEFI go in one boot partition.
The GRUB template reads the three payloads from that ext4 partition.
The project does not repartition UFS.

## Requirements

- The [build tools and pinned Project Mu sources](build.md), plus
  Android platform-tools, `unpack_bootimg`, `mkbootimg`, `avbtool`,
  LZ4, gzip, CPIO, and Zstandard if the recovery fragment uses it.
- A verified backup of the current boot image, companion Android
  partitions, and GPT. Keep the backup off the tablet. Check that
  a separately bootable Arch installation, recovery environment, or
  stock download agent can restore the target slot if it fails.
- Read access to the installed Android boot images and to the effective
  device trees for normal Android and recovery. A rooted capture
  environment can read `/sys/firmware/fdt`. Save the binary DTB from
  each mode when available, and save `/proc/bootconfig` with it.
- An AVB signing key accepted for the target slot. The public key
  must match the `boot` chain descriptor in that slot's `vbmeta`.
  Inspect the working slot's metadata and rollback index with
  `avbtool info_image`. Signing keys and extracted firmware images are
  specific to the installation.

## Prepare the files GRUB reads

1. From the known-good Android setup, save that slot's `boot`,
   `init_boot`, and `vendor_boot`. Unpack them into separate directories
   with `unpack_bootimg --boot_img FILE --out DIRECTORY --format=mkbootimg`.
   Decompress the kernel from `boot` into an ARM64 `Image`. The working
   Aphelion image used gzip. Check the compression before decoding.
2. Decode the generic ramdisk from `init_boot` and the platform and
   recovery fragments from `vendor_boot` to newc CPIO. The working
   normal fragments used legacy LZ4. Its OrangeFox fragment was Zstandard
   with a four-byte zero prefix and zero alignment padding.
   Use the names and types reported by the unpacker.
3. For LineageOS, combine the platform archive followed by the generic
   archive. For OrangeFox, use platform, recovery, then generic.
   Gzip each concatenation as a single stream and append a Linux
   bootconfig trailer with the settings captured for that mode.
   The normal bootconfig on the tested setup used
   `androidboot.force_normal_boot = "1"`. The recovery bootconfig
   omitted that setting. The Android slot suffix must identify the
   installed Android system.
4. Use the effective DTB for each mode and preserve its memory banks,
   fixed reservations, and mode properties. The loader inserts the
   new initramfs addresses. Remove the old `linux,initrd-start`,
   `linux,initrd-end`, and `kaslr-seed` properties from `/chosen`.
   Keep the original `bootargs`, including the `bootconfig` option.
   If only the live sysfs tree is accessible, verify the resulting
   DTB and original node order. A direct sysfs round trip changed
   probe order during bring-up. Reserve addresses can also differ
   between LK versions and between slots.
5. On the ext4 volume named in the menu configuration, create
   `/boot/tb375fc-lineage`, `/boot/tb375fc-recovery`, and
   `/boot/tb375fc-efi`. Put the Android `Image` in
   `tb375fc-lineage`, put `board.dtb` and `initrd` in each Android
   or recovery directory, and put the Arch EFI-stub `Image` in
   `tb375fc-efi`. The tested Arch kernel included its initramfs and used
   the [Lenovo EFI handoff patch](../patches/tb375fc-efi-kernel.patch).

After decoding the fragments, make the gzip streams as follows.

```sh
cat platform.cpio generic.cpio | gzip -n > lineage.gz
cat platform.cpio orangefox.cpio generic.cpio | gzip -n > recovery.gz
```

Append the bootconfig trailer once for each mode. The example below
builds the LineageOS initramfs. Use `recovery.gz` and the recovery
bootconfig to produce `recovery-initrd`.

```sh
python3 - lineage.gz lineage-bootconfig.txt lineage-initrd <<'PY'
from pathlib import Path
import struct
import sys

ramdisk, config, output = map(Path, sys.argv[1:])
payload = ramdisk.read_bytes()
settings = config.read_bytes().rstrip(b'\x00\n') + b'\n'
settings += b'\x00' * (-(len(payload) + len(settings) + 20) % 4)
trailer = struct.pack('<II', len(settings), sum(settings)) + b'#BOOTCONFIG\n'
with output.open('xb') as stream:
    stream.write(payload)
    stream.write(settings)
    stream.write(trailer)
PY
```

Prepare the EFI application and the two size headers using the firmware
build output and the exact files that will be stored on UFS.

```sh
app=build/tablet-mu/Build/TB375FC/DEBUG_CLANGPDB/AARCH64/TB375FCNativeLineage.efi
python3 uefi/prepare-native-lineage.py "$app" Android-Image lineage-initrd build/lineage-native
python3 uefi/prepare-native-lineage.py "$app" Android-Image recovery-initrd build/recovery-native
```

Copy `native.efi` and `native.hdr` from `build/lineage-native` into
`/boot/tb375fc-lineage`. Copy only `native.hdr` from
`build/recovery-native` into `/boot/tb375fc-recovery`. The recovery
entry shares `native.efi` and the Android kernel with LineageOS.
Verify the copied files against their host hashes.

## Create and sign the boot image

The tested LK accepts an Android boot v4 container with a legacy LZ4
kernel payload. This example uses the tested 64 MiB boot partition
and RSA-2048 signing profile. Verify the size, algorithm, and rollback
index against the original image for your device before building.
Set `AVB_KEY` to the path to your accepted signing key and
`BOOT_ROLLBACK_INDEX` to the required index.

```sh
lz4 -l -12 build/tablet/Image build/tablet/Image.lz4
lz4 -dc build/tablet/Image.lz4 | cmp build/tablet/Image -
mkbootimg --header_version 4 --kernel build/tablet/Image.lz4 \
  --cmdline '' -o build/tablet/boot.img
avbtool add_hash_footer --image build/tablet/boot.img \
  --partition_name boot --partition_size 67108864 \
  --algorithm SHA256_RSA2048 --hash_algorithm sha256 \
  --rollback_index "$BOOT_ROLLBACK_INDEX" --key "$AVB_KEY"
avbtool verify_image --image build/tablet/boot.img --key "$AVB_KEY"
sha256sum build/tablet/boot.img
```

Keep the AVB descriptor name `boot` for a slotted boot partition.
The full-size image replaces any old AVB footer at the end of the
partition. The verification command expects the file name `boot.img`.

## Flash and verify

1. Before writing, confirm the target is `boot_a`, compare its current
   bytes with your backup, and confirm a working fallback. Check
   that no Android OTA or snapshot merge is in progress.
2. In an authorized Fastboot environment that supports writing the target,
   run `fastboot getvar partition-size:boot_a` and
   `fastboot flash boot_a build/tablet/boot.img`. On the tested locked
   slot, installation instead used root Arch from the separate boot
   path. From that environment, check the partition label and size
   with `lsblk` and `blockdev --getsize64 /dev/disk/by-partlabel/boot_a`.
   Write with `dd if=boot.img of=/dev/disk/by-partlabel/boot_a bs=1M conv=fsync`,
   then run `sha256sum /dev/disk/by-partlabel/boot_a` and compare with
   the signed file. Keep the previous signed image ready for restoration.
3. Select A with Fastboot's `fastboot set_active a` where supported.
   Re-enter the physical bootloader if necessary to verify
   `fastboot getvar current-slot`, then reboot. Keep the fallback
   slot available through the first verification.
4. GRUB should show its standard text menu. Volume selects an entry
   and power confirms. Let the five-second counter expire to check
   the default LineageOS path. Confirm `getprop sys.boot_completed`
   returns `1` and `/proc/cmdline` includes
   `tb375fc.lineage_trial=native-memory`. Verify OrangeFox in a
   separate pass with its recovery process and verify Arch by checking
   the root mount and `systemctl is-active multi-user.target`.

If A fails, use the independent boot environment to restore its
original full image, compare the readback hash, and select A again.
The boot manager does not need a change to the GPT or to the other
Android slot components.
