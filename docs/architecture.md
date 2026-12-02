# Architecture

The boot path is LK → ARM64 entry trampoline → Project Mu SEC/DXE → embedded GRUB. The deployment uses `boot_a`. GRUB reads the system payloads from UFS.

- **LK handoff.** The trampoline verifies the inherited entry conditions and records the address of LK's DTB. DXE checks fixed memory reservations before using its RAM arena. The tested LK placed the image at `0x40000000` and the DTB at `0x47c80000`.
- **Display and input.** GOP exposes the inherited framebuffer. Physical volume and power keys provide navigation and confirmation through EFI Simple Text Input.
- **Storage.** The native driver checks the MT6897 controller and DMA layout, initializes the UFS link, and publishes the data LUN through read-only EFI Block I/O. DiskIoDxe and PartitionDxe expose the GPT partitions to GRUB. The native driver currently expects LUN 2 and the geometry observed on the 256 GB unit.
- **Linux handoff.** UEFI passes a copy of the LK DTB to the EFI stub. The downstream kernel patch retains the native Lenovo DTB and imports the EFI handoff properties. UEFI quiesces its storage controller at `ExitBootServices` before Linux takes over. The prototype uses the native DT memory banks and disables EFI runtime services in the trial kernel configuration.
- **Android and recovery handoff.** GRUB passes the Android kernel and the selected initramfs to a small EFI application. It enters the unmodified Android kernel through the native ARM64 protocol with the board DTB and its original RAM banks.

The [kernel patch](../patches/tb375fc-efi-kernel.patch) applies to the downstream Lenovo kernel tree used for this bring-up. It assumes that tree already has the embedded Lenovo DTB and board support. The [GRUB template](../uefi/grub-arch.cfg.example) illustrates the filesystem UUID lookup and EFI kernel entry with placeholders for installation-specific values.

Verify the current LK handoff and an independent restore path before deploying a new image.
