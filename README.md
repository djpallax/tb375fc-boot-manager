# TB375FC Boot Manager

An experimental ARM64 UEFI and GRUB boot manager for the Lenovo Xiaoxin Pad Pro 12.7 (TB375FC, MediaTek MT6897).

## Hardware status

LineageOS 24.0, OrangeFox Recovery, and Arch Linux boot from the same
GRUB menu in `boot_a` on a tested 12 GB / 256 GB unit. The volume buttons
move the selection and power confirms it. The default is LineageOS
after five seconds.

## Roadmap

- Add Windows on ARM and Linux rescue targets.
- Add reboot and power-off actions.
- Discover boot targets automatically.

## Project records

- [Build and test](docs/build.md)
- [Prepare, sign, and install on the tablet](docs/install.md)
- [Architecture and hardware assumptions](docs/architecture.md)
- [Bring-up history](docs/bring-up.md)
- [Third-party dependencies and licenses](THIRD_PARTY.md)
