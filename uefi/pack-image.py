#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause-Patent
"""Build the bounded RAM Image that contains the Mu firmware volume."""
import argparse
import struct
from pathlib import Path


def pack(entry, firmware):
    firmware_offset = 0x200000
    if not 64 <= len(entry) < firmware_offset or entry[56:60] != b"ARM\x64":
        raise ValueError("Invalid AArch64 entry Image")
    arena_size, = struct.unpack_from("<Q", entry, 16)
    if arena_size not in (0x1400000, 0x4000000, 0x7c00000):
        raise ValueError("Unknown diagnostic or GRUB arena size")

    if len(firmware) != 0x200000 or firmware[40:44] != b"_FVH":
        raise ValueError("Expected the 2 MiB TB375FC firmware volume")
    volume_size = struct.unpack_from("<Q", firmware, 32)[0]
    header_size = struct.unpack_from("<H", firmware, 48)[0]
    if volume_size != len(firmware) or not 56 <= header_size <= len(firmware) or header_size % 2:
        raise ValueError("Invalid firmware volume geometry")
    if sum(struct.unpack_from(f"<{header_size // 2}H", firmware)) & 0xFFFF:
        raise ValueError("Invalid firmware volume header checksum")

    # GenFv places a branch to SEC in the first word of the FV.
    branch, = struct.unpack_from("<I", firmware)
    displacement = (branch & 0x03FFFFFF) * 4
    if branch >> 26 != 5 or not header_size <= displacement < volume_size:
        raise ValueError("Firmware volume lacks a valid AArch64 SEC branch")

    image = bytearray(arena_size)
    image[:len(entry)] = entry
    image[firmware_offset:firmware_offset + len(firmware)] = firmware
    return image


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("entry", type=Path)
    parser.add_argument("firmware", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    image = pack(args.entry.read_bytes(), args.firmware.read_bytes())
    with args.output.open("xb") as output:
        output.write(image)
