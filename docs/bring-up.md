# Bring-up history

## November 29, 2026 — firmware diagnostics

- Reached DXE under QEMU and on the tablet. Verified Boot Services, the original LK DTB CRC, drawing to the inherited framebuffer, and a controlled PSCI reset.
- Verified the tablet's UART0 internal loopback. The external serial path was outside this test.
- Observed the native UFS controller registers after LK with the controller disabled. QEMU used a separate emulated UFS controller.

## December 1, 2026 — Arch Linux from internal UFS

- Displayed the embedded ARM64 GRUB menu on the tablet.
- Initialized native UFS and read the primary GPT header sector on LUN 2. Its CRC32 matched the reference read from Arch.
- Published read-only Block I/O. GRUB found the Arch ext4 partition and read files on it. A subsequent test loaded the full kernel image and read the entire initramfs before returning to firmware.
- GRUB launched the Lenovo-specific kernel through EFI. Linux recognized the handoff, retained the native DT memory banks, mounted the existing Arch root, and reached `multi-user.target`.
- Verified the audited A-slot images and both GPT copies against the baseline after the Arch boot. Verified a second Arch boot through GRUB.

These hardware results apply to one TB375FC with 12 GB of RAM and 256 GB of UFS. The Windows, Android menu-entry, recovery menu-entry, and final slot-A paths are roadmap items.
