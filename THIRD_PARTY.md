# Third-party dependencies and licenses

This repository contains board-specific source, an isolated Linux patch, and test tooling. Upstream code is obtained separately at build time.

| Component | Role | Revision used |
| --- | --- | --- |
| [Xiaomi 14T UEFI port](https://github.com/soundrust5/Port-woa-uefi-Xiaomi-14T) and Mu-Silicium | Build integration, early firmware, framebuffer implementation, and MT6897 UFS reference | `888cc275616fe60ce9f9a62608563a63b340d4e3` |
| [Project Mu Basecore](https://github.com/microsoft/mu_basecore) | UEFI core, device drivers, Shell, and BaseTools | `7e2a44a7129856365a8d71eff83de38877b47e66` |
| Project Mu Common/Mu | Common platform support | `d491bf02de6974425e247e4b7d33a99b6d66d225` |
| Project Mu Common/Mu_OEM_Sample | OEM platform support | `841317731fb907cd366222d831a96ab0974b4101` |
| [GNU GRUB](https://www.gnu.org/software/grub/) | ARM64 EFI boot menu and Linux loader | 2.16-1 in the test environment |
| [DejaVu Sans Mono](https://dejavu-fonts.github.io/License.html) | Font of the large menu, converted by `grub-mkfont` at build time and embedded in the image | Bitstream Vera and Arev licenses |
| [Linux kernel](https://docs.kernel.org/process/license-rules.html) | Target of the EFI handoff patch | Downstream Lenovo `7.3.6-tb375fc` |

[edk2-mtk](https://github.com/linux-mediatek/edk2-mtk/tree/fdb0ef928ac70ff0f2725b4cb302db4d25a55c47) served as another reference for the ARM64 entry and LK handoff.

Local firmware files identify their license as `BSD-2-Clause-Patent`. See [LICENSE](LICENSE). The [Linux patch](patches/tb375fc-efi-kernel.patch) follows the licenses of the files it modifies. See [the Linux GPL-2.0 license text](LICENSES/GPL-2.0-only.txt). Upstream works retain their original copyright notices and licenses.
