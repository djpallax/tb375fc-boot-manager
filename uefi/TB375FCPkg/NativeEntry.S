// SPDX-License-Identifier: BSD-2-Clause-Patent
#include <AsmMacroLib.h>

ASM_FUNC (EnterNativeLinux)
    // The firmware identity maps the loader and payload.
    mov x4, x0
    mov x0, x1
    mov x1, xzr
    mov x2, xzr
    mov x3, xzr
    msr daifset, #0xf
    dsb sy
    ic iallu
    dsb sy
    isb
    mrs x5, CurrentEL
    cmp x5, #8
    b.eq 1f
    mrs x5, sctlr_el1
    bic x5, x5, #1
    bic x5, x5, #4
    msr sctlr_el1, x5
    isb
    br x4
1:
    mrs x5, sctlr_el2
    bic x5, x5, #1
    bic x5, x5, #4
    msr sctlr_el2, x5
    isb
    br x4
