# TB375FC Boot Manager

An experimental ARM64 UEFI and GRUB boot manager for the Lenovo Xiaoxin Pad Pro 12.7 (TB375FC, MediaTek MT6897).

## Hardware status

LineageOS 24.0, OrangeFox Recovery, and Arch Linux boot from the same
GRUB menu in `boot_a` on a tested 12 GB / 256 GB unit. The volume buttons
move the selection and power confirms it. The keyboard cover works too:
arrows, Enter, `e` to edit an entry, and its top left key as Esc. The
default is LineageOS after five seconds.

The menu is read from disk and can be changed without flashing. From Arch,
or from a root shell in Android or OrangeFox, `tb375fc-grub` changes the
default entry, picks the entry for the next start only, and installs a new
boot image in the slot that is not in use. `reboot recovery` goes straight
to OrangeFox from Arch and from Android.

## Roadmap

- Add a Windows on ARM target.
- Discover boot targets automatically.

## Project records

- [Build and test](docs/build.md)
- [Prepare, sign, and install on the tablet](docs/install.md)
- [The large menu, rescue mode, and `tb375fc-grub`](docs/menu.md)
- [Architecture and hardware assumptions](docs/architecture.md)
- [Bring-up history](docs/bring-up.md)
- [Third-party dependencies and licenses](THIRD_PARTY.md)
