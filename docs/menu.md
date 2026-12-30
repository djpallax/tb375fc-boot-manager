# The large menu, rescue mode, and `tb375fc-grub`

## Files on the ext4 volume

| Path | Content |
| --- | --- |
| `/boot/tb375fc-grub/menu.cfg` | The entries, from `uefi/menu/menu.cfg` and `entries.cfg`. Its last line has to stay last. |
| `/boot/tb375fc-grub/settings.cfg` | Default entry and seconds to wait. Written by the tool. |
| `/boot/tb375fc-grub/recovery.img`, `ram.img` | Initramfs of the rescue entries. Built by the tool. |
| `/boot/tb375fc-efi/Image`, `Image.anterior` | The Arch kernel and the one before it. |
| `/var/lib/tb375fc-grub/` | Copies of every boot image that was replaced. |

If the menu on disk does not load, the image shows its own copy of the entries.
Otherwise that copy is under "Menú de respaldo".

## Install the tool

Copy `tools/tb375fc-grub` to `/usr/local/sbin`, both services to
`/etc/systemd/system`, and `recovery/*` to `/usr/local/lib/tb375fc-grub` in
Arch. Enable both services, then run `tb375fc-grub recovery` and
`tb375fc-grub check`. In Android, copy the same script to the tablet and run it
with `sh` as root. It mounts the Arch volume while it works.

## Choose what starts

```sh
tb375fc-grub entradas            # names that the next three accept
tb375fc-grub defecto arch        # always
tb375fc-grub proximo rescate     # the next start only
tb375fc-grub reiniciar recovery  # the same, and restart now
```

From Arch, `reboot recovery`, `reboot arch`, and the other names work too. A
one-time request is erased before it is used, so a failed start does not repeat
it. LineageOS and OrangeFox start only from slot A.

## Update

`tb375fc-grub actualizar boot.img` needs a signed 64 MiB image and its
`boot.img.sha256`. It keeps a copy of the image it replaces, writes the slot
that is not in use, and gives it one try. If Arch starts from it, the tool
copies it to the other slot. If it does not, LK returns to the old one. A saved
`.img.gz` copy can be given instead, to go back.

`tb375fc-grub kernel Image` replaces the Arch kernel and keeps the current one
as the previous kernel. `tb375fc-grub registro` prints the messages of the
firmware in the last start.

## Rescue mode

The rescue entry checks the Arch disk, then starts Arch without the desktop,
the GPU, the camera, or the sensors, with Wi-Fi, SSH, the keyboard, and a USB
console. If the disk is missing or needs a manual repair it stops at a shell in
memory, on the screen and on USB. "Consola en memoria" goes there directly and
never touches the disk.

The kernel command line is fixed, so the initramfs is what selects this mode.
The kernel has to be built **without** `CONFIG_INITRAMFS_FORCE`; with it, the
entry starts the normal system. This is safe here because the firmware removes
the Android initramfs that LK passes. A kernel started directly by LK still
needs the option. The previous kernel can only be used for rescue if it was
built the same way.
