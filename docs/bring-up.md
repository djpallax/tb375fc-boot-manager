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

These hardware results apply to one TB375FC with 12 GB of RAM and 256 GB of UFS.

## Single-slot menu checkpoint

LineageOS, OrangeFox, and Arch were exercised from the same menu in
`boot_a`. LineageOS completed startup, OrangeFox exposed its recovery
session over ADB, and Arch mounted its UFS root and reached
`multi-user.target`.

### Display and input experiments

| Menu | Result on the tablet |
| --- | --- |
| Standard EFI text console | Small text and responsive physical buttons. This is the checkpoint's default. |
| GRUB `gfxterm`, 48 px font at 2944 × 1840 | More readable, with visibly delayed selection. The first report estimated 35 s from confirmation to animation. |
| 48 px menu, switching to the EFI text console after confirmation | The operator measured about 5 s from confirmation to the loading message, then about 22 s to the animation. |
| GRUB `gfxmenu`, 40 px font and redraw limited to the boot list | QEMU verified rendering and navigation. The tablet booted LineageOS, but physical button response remained slow and the visual style changed. |
| EFI text console scaled ×2 in firmware | The tablet briefly flickered and fell back to the other slot. This variant also changed buffering on UFS reads, so the failure was not isolated. |

The final checkpoint restored the standard GRUB text renderer, kept
the three short labels, and selected LineageOS after five seconds.
The signed A-slot image matched readback and LineageOS completed
startup on the tablet. The operator confirmed responsive physical
buttons and measured about 19 s from confirmation to the first visible
boot animation. The boot-control HAL reported slot A active and marked
successful.

In the 22 s timing run, the kernel logged **4.91 s** to load 186
modules. Android started SurfaceFlinger at **17.58 s** and
`bootanim` at **20.15 s** after kernel entry. This puts most of the
post-message wait in Android. The approximately 2 s difference is
an estimate that also includes the gap from service start to the
first visible frame. Firmware timestamps were unavailable in ramoops
for that run. Other successful runs started `bootanim` at roughly
18.6–19.1 s, with about 4.9 s spent loading the same 186 modules.
No Android startup optimization was validated in this checkpoint.

## December 30, 2026: large menu, keyboard cover, and rescue mode

- The large `gfxterm` menu responds at once after the framebuffer copies were
  reworked. The operator confirmed the speed with the physical buttons.
- The keyboard cover stayed silent through three images. Tests from Linux
  reproduced only the part of the LK state that had been guessed. A dump of
  the pin, clock, and PMIC registers from the firmware, compared with one from
  Linux, showed the last cause: LK leaves VTP off. The operator confirmed
  arrows, Enter, Esc, and the editor.
- Started without touching the menu: Arch and rescue mode with a one-time
  request, OrangeFox with `reboot recovery` from Arch and `adb reboot recovery`
  from LineageOS, and LineageOS as the default.
- Arch started with the previous kernel, and the console in memory answered over
  USB with the keyboard attached and the disk untouched.
- `tb375fc-grub` ran from Arch, OrangeFox, and LineageOS with `adb root`.
  Installing a boot image from Android was not tried.
- Rescue mode needs a kernel without `CONFIG_INITRAMFS_FORCE`. The first try
  started the normal desktop, as the kernel ignored the initramfs.
- After a forced power-off with the power button, one start had no Wi-Fi: LK
  had not passed the radio memory that the kernel checks. A normal restart
  brought it back. The cause was not confirmed.
