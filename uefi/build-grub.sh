#!/usr/bin/env bash
# SPDX-License-Identifier: BSD-2-Clause-Patent
# Build the standalone ARM64 GRUB executable.
set -euo pipefail
modules=$(realpath "${1:?path to GRUB arm64-efi modules}")
out=$(realpath -m "${2:?path for the new grub.efi}")
here=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
config=$(realpath "${3:-$here/grub-menu.cfg}")
grub_modules="normal minicmd echo"
if [[ $# -ge 3 ]]; then
    grub_modules+=" part_gpt ext2 search_fs_uuid linux boot sleep"
fi
test ! -e "$out"
test -f "$modules/moddep.lst"
test -s "$config"
compression=()
if [[ $# -ge 4 ]]; then
    [[ $# == 4 && $4 == reboot-dispatch ]]
    grub_modules+=" test"
    [[ $(grep -Fc "menuentry 'OrangeFox Recovery'" "$config") == 1 ]]
    dispatch_config=$(mktemp)
    trap 'rm -f -- "$dispatch_config"' EXIT
    awk '
        { print }
        /^set timeout=/ {
            print "set tb375fc_bcb_recovery=0"
            print "if [ \"$tb375fc_bcb_recovery\" = 1 ]; then"
            print "    set default=\047OrangeFox Recovery\047"
            print "    set timeout=0"
            print "fi"
            timeout_found++
        }
        END { exit (timeout_found != 1) }
    ' "$config" > "$dispatch_config"
    config=$dispatch_config
    compression=(--compress=no)
fi
grub-script-check "$config"
grub-mkstandalone -O arm64-efi -d "$modules" -o "$out" \
    --locales="" --fonts="" --themes="" "${compression[@]}" --install-modules="$grub_modules" \
    "boot/grub/grub.cfg=$config"
grub-file --is-arm64-efi "$out"
