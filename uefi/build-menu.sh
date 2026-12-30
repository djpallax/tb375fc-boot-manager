#!/usr/bin/env bash
# SPDX-License-Identifier: BSD-2-Clause-Patent
# Build the GRUB executable with the large menu that reads its entries from disk.
set -euo pipefail
modules=$(realpath "${1:?path to GRUB arm64-efi modules}")
out=$(realpath -m "${2:?path for the new grub.efi}")
uuid=${3:?UUID of the ext4 filesystem with /boot/tb375fc-grub}
font=$(realpath "${4:?monospaced TrueType font}")
size=${5:-48}
here=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
test ! -e "$out"
test -f "$modules/moddep.lst"
[[ $uuid =~ ^[0-9a-f]{8}(-[0-9a-f]{4}){3}-[0-9a-f]{12}$ ]]
stage=$(mktemp -d)
trap 'rm -rf -- "$stage"' EXIT
sed "s/REPLACE_WITH_PAYLOAD_FILESYSTEM_UUID/$uuid/" "$here/menu/embedded.cfg.example" > "$stage/grub.cfg"
grep -Fq "$uuid" "$stage/grub.cfg"
# The firmware looks for exactly one copy of this line.
[[ $(cat "$stage/grub.cfg" "$here/menu/entries.cfg" | grep -Fxc 'set tb375fc_bcb_recovery=0') == 1 ]]
[[ $(cat "$stage/grub.cfg" "$here/menu/entries.cfg" | grep -Fxc 'set tb375fc_next="" #-------------------------------') == 1 ]]
grub-script-check "$stage/grub.cfg"
grub-script-check "$here/menu/entries.cfg"
# Basic Latin and Latin-1, arrows, and the lines of the menu box
grub-mkfont -s "$size" -r 0x20-0x7e,0xa0-0xff,0x2190-0x2193,0x2500-0x257f -o "$stage/menu.pf2" "$font"
grub-mkstandalone -O arm64-efi -d "$modules" -o "$out" --locales="" --fonts="" --themes="" --compress=no \
    --install-modules="normal minicmd echo terminal test configfile font gfxterm efi_gop part_gpt ext2 search_fs_uuid linux boot sleep reboot halt ls cat help" \
    "boot/grub/grub.cfg=$stage/grub.cfg" "boot/grub/entries.cfg=$here/menu/entries.cfg" \
    "boot/grub/fonts/menu.pf2=$stage/menu.pf2"
grub-file --is-arm64-efi "$out"
