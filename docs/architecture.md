# Architecture

The bring-up path is LK → ARM64 entry trampoline → Project Mu SEC/DXE → embedded GRUB → Linux EFI stub → the existing Arch installation. The intended deployment will use `boot_a`. The test target was `boot_b`. The board code keeps those deployment decisions outside the firmware boot logic.

- **LK handoff.** The trampoline verifies the inherited entry conditions and records the address of LK's DTB. DXE checks fixed memory reservations before using its RAM arena. The tested LK placed the image at `0x40000000` and the DTB at `0x47c80000`.
- **Display.** GOP and an EFI text console expose the inherited framebuffer. The proof of concept used a timed menu with synthesized empty input. Panel reinitialization and input support are open work.
- **Storage.** The native driver checks the MT6897 controller and DMA layout, initializes the UFS link, and publishes the data LUN through read-only EFI Block I/O. DiskIoDxe and PartitionDxe expose the GPT partitions to GRUB. The native driver currently expects LUN 2 and the geometry observed on the 256 GB unit.
- **Linux handoff.** UEFI passes a copy of the LK DTB to the EFI stub. The downstream kernel patch retains the native Lenovo DTB and imports the EFI handoff properties. UEFI quiesces its storage controller at `ExitBootServices` before Linux takes over. The prototype uses the native DT memory banks and disables EFI runtime services in the trial kernel configuration.

The [kernel patch](../patches/tb375fc-efi-kernel.patch) applies to the downstream Lenovo kernel tree used for this bring-up. It assumes that tree already has the embedded Lenovo DTB and board support. The [GRUB template](../uefi/grub-arch.cfg.example) illustrates the filesystem UUID lookup and EFI kernel entry with placeholders for installation-specific values.

Before deploying to `boot_a`, verify the LK handoff on that slot, define the Android and recovery transitions, and test an independent recovery route.
