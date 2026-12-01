#!/usr/bin/env bash
# SPDX-License-Identifier: BSD-2-Clause-Patent
# Build the standalone ARM64 GRUB executable.
set -euo pipefail
modules=$(realpath "${1:?path to GRUB arm64-efi modules}")
out=$(realpath -m "${2:?path for the new grub.efi}")
here=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
config=$(realpath "${3:-$here/grub-menu.cfg}")
grub_modules="normal minicmd echo"
if [[ $# == 3 ]]; then
    grub_modules+=" part_gpt ext2 search_fs_uuid linux boot sleep"
fi
test ! -e "$out"
test -f "$modules/moddep.lst"
test -s "$config"
grub-script-check "$config"
grub-mkstandalone -O arm64-efi -d "$modules" -o "$out" \
    --locales="" --fonts="" --themes="" --install-modules="$grub_modules" \
    "boot/grub/grub.cfg=$config"
grub-file --is-arm64-efi "$out"
