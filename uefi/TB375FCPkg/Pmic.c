// SPDX-License-Identifier: BSD-2-Clause-Patent
// Registers of the power chips, over the PMIF software channel 2.
#ifndef TB375FC_KEYBOARD_TEST
#include <Uefi.h>
#include <Library/IoLib.h>
#include <Library/TimerLib.h>
#include "Handoff.h"
#endif

#define PMIF_BASE   0x1CC04000

STATIC BOOLEAN
WaitPmif (UINT32 State)
{
  UINTN Attempt;

  for (Attempt = 0; Attempt < 100; Attempt++) {
    if (((MmioRead32 (PMIF_BASE + 0x8A8) >> 1) & 7) == State) {
      return TRUE;
    }
    MicroSecondDelay (10);
  }
  return FALSE;
}

BOOLEAN
ReadPmic (UINT8 Slave, UINT16 Address, UINT8 *Value)
{
  if ((MmioRead32 (PMIF_BASE) & BIT0) == 0 || !WaitPmif (0)) {
    return FALSE;
  }
  MmioWrite32 (PMIF_BASE + 0x880, 0xC0000000 | (UINT32)Slave << 24 | Address);
  if (!WaitPmif (6)) {
    return FALSE;
  }
  *Value = (UINT8)MmioRead32 (PMIF_BASE + 0x894);
  MmioWrite32 (PMIF_BASE + 0x8A4, 1);
  return WaitPmif (0);
}

BOOLEAN
WritePmic (UINT8 Slave, UINT16 Address, UINT8 Value)
{
  if ((MmioRead32 (PMIF_BASE) & BIT0) == 0 || !WaitPmif (0)) {
    return FALSE;
  }
  MmioWrite32 (PMIF_BASE + 0x884, Value);
  MmioWrite32 (PMIF_BASE + 0x880, 0xE0000000 | (UINT32)Slave << 24 | Address);
  return WaitPmif (0);
}
