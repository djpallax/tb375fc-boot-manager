# TB375FC Boot Manager

An experimental ARM64 UEFI and GRUB boot manager for the Lenovo Xiaoxin Pad Pro 12.7 (TB375FC, MediaTek MT6897).

## Hardware status

Arch Linux boots through GRUB from the tablet's internal UFS on a tested 12 GB / 256 GB unit. The proof of concept displayed the GRUB menu on the built-in screen, exposed read-only UFS Block I/O, and passed control to a Lenovo-specific Linux kernel. Arch reached `multi-user.target` on the existing ext4 installation.

The hardware prototype ran in `boot_b` with LineageOS preserved in `boot_a` as an independent boot path. The public build and test instructions target QEMU. The firmware source includes the board-specific paths used during bring-up.

## Roadmap

- Host the boot manager in `boot_a` and retain an independent recovery path.
- Offer boot targets for Android, Windows on ARM, Linux, and Linux rescue tools.
- Add recovery, reboot, and power-off actions.
- Support menu input and discover boot targets automatically.

Android currently uses its existing slot. Android and recovery menu entries, Windows boot, and deployment in `boot_a` are planned.

## Project records

- [Build and test in QEMU](docs/build.md)
- [Architecture and hardware assumptions](docs/architecture.md)
- [Bring-up history](docs/bring-up.md)
- [Third-party dependencies and licenses](THIRD_PARTY.md)
