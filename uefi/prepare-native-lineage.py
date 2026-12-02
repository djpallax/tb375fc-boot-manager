#!/usr/bin/env python3
"""Prepare metadata for loading an existing ARM64 Image and initramfs via GRUB."""

import argparse
from pathlib import Path
import struct


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("application", type=Path)
    parser.add_argument("image", type=Path)
    parser.add_argument("initramfs", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()

    application = bytearray(args.application.read_bytes())
    if len(application) < 64 or application[:2] != b"MZ":
        parser.error("expected the built AArch64 EFI application")
    pe = struct.unpack_from("<I", application, 60)[0]
    if (
        pe < 64
        or pe + 96 > len(application)
        or application[pe : pe + 6] != b"PE\0\0\x64\xaa"
        or application[pe + 24 : pe + 26] != b"\x0b\x02"
    ):
        parser.error("expected a PE32+ AArch64 EFI application")

    # GRUB enables LoadFile2 for EFI Linux images with MajorImageVersion >= 1.
    struct.pack_into("<H", application, pe + 24 + 44, 1)

    with args.image.open("rb") as stream:
        header = stream.read(64)
    image_size = args.image.stat().st_size
    initrd_size = args.initramfs.stat().st_size
    if len(header) != 64 or header[56:60] != b"ARM\x64":
        parser.error("expected an uncompressed AArch64 Image")
    text_offset, memory_size, flags = struct.unpack_from("<QQQ", header, 8)
    if (
        text_offset != 0
        or flags & 1
        or image_size % 4
        or initrd_size % 4
        or initrd_size < 4
        or memory_size < image_size
        or memory_size - image_size > 8 * (1 << 20) - 4096
        or image_size + initrd_size + 16 > 88 * (1 << 20)
    ):
        parser.error("Image or initramfs does not fit the native loader layout")

    args.output.mkdir()
    (args.output / "native.efi").write_bytes(application)
    (args.output / "native.hdr").write_bytes(
        struct.pack("<8sII", b"TB37LNX1", image_size, initrd_size)
    )


if __name__ == "__main__":
    main()
