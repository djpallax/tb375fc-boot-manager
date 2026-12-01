// SPDX-License-Identifier: BSD-2-Clause-Patent
#include <Library/BaseLib.h>
#include <Library/FdtLib.h>
#include <Library/IoLib.h>
#include <Library/PrintLib.h>
#include "Handoff.h"

STATIC BOOLEAN
ReadCell (CONST VOID *Fdt, INT32 Node, CONST CHAR8 *Name, UINT32 Expected)
{
  INT32 Length;
  CONST UINT32 *Value = FdtGetProp (Fdt, Node, Name, &Length);

  return Value != NULL && Length == sizeof (*Value) && Fdt32ToCpu (*Value) == Expected;
}

STATIC UINT64
ReadPair (CONST UINT32 *Cells)
{
  return ((UINT64)Fdt32ToCpu (Cells[0]) << 32) | Fdt32ToCpu (Cells[1]);
}

STATIC BOOLEAN
OverlapsImage (UINT64 Base, UINT64 Size)
{
  return Size != 0 && (Size > MAX_UINT64 - Base ||
                      (Base < TB375FC_HEAP_END && Base + Size > 0x40000000));
}

STATIC BOOLEAN
CheckMemreserve (CONST VOID *Fdt)
{
  UINT32 End = FdtOffsetDtStruct (Fdt);
  UINT32 Offset = FdtOffsetMemRsvmap (Fdt);
  CONST UINT32 *Entry;
  UINT64 Base, Size;

  if (End > FdtTotalSize (Fdt) || Offset < sizeof (FDT_HEADER) || (Offset & 7) != 0) {
    return FALSE;
  }

  while (Offset <= End && End - Offset >= 16) {
    Entry = (CONST UINT32 *)((CONST UINT8 *)Fdt + Offset);
    Base = ReadPair (Entry);
    Size = ReadPair (Entry + 2);
    if (Base == 0 && Size == 0) {
      return TRUE;
    }

    if (OverlapsImage (Base, Size)) {
      return FALSE;
    }

    Offset += 16;
  }

  return FALSE;
}

BOOLEAN
ReadLkHandoff (OUT LK_HANDOFF *Handoff)
{
  CONST VOID *Fdt = (CONST VOID *)(UINTN)*(CONST UINT64 *)0x401FF000;
  INT32 Chosen, Reserved, Node, Length, Index;
  CONST UINT32 *Reg;
  UINT64 Base, Size;
  BOOLEAN Framebuffer = FALSE;
  BOOLEAN Ramoops = FALSE;

  if (Fdt != (CONST VOID *)0x47C80000 || FdtTotalSize (Fdt) > 0x200000 ||
      FdtCheckHeader (Fdt) != 0 || !CheckMemreserve (Fdt)) {
    return FALSE;
  }

  Reserved = FdtPathOffset (Fdt, "/reserved-memory");
  Chosen = FdtPathOffset (Fdt, "/chosen");
  if (Reserved < 0 || Chosen < 0 ||
      !ReadCell (Fdt, Reserved, "#address-cells", 2) ||
      !ReadCell (Fdt, Reserved, "#size-cells", 2)) {
    return FALSE;
  }

  FdtForEachSubnode (Node, Fdt, Reserved) {
    Reg = FdtGetProp (Fdt, Node, "reg", &Length);
    if (Reg == NULL) {
      if (Length == -FDT_ERR_NOTFOUND) {
        continue; // Dynamic reservation, to be allocated by the OS.
      }

      return FALSE;
    }

    if (Length <= 0 || (Length % 16) != 0) {
      return FALSE;
    }

    for (Index = 0; Index < Length / 4; Index += 4) {
      Base = ReadPair (Reg + Index);
      Size = ReadPair (Reg + Index + 2);
      if (OverlapsImage (Base, Size)) {
        return FALSE;
      }

      Framebuffer |= Base == TB375FC_FRAMEBUFFER && Size == 0x3E90000;
      Ramoops |= Base == 0x48090000 && Size == 0xE0000;
    }
  }

  if (Node != -FDT_ERR_NOTFOUND) {
    return FALSE;
  }

  Handoff->Fdt = Fdt;
  Handoff->Size = FdtTotalSize (Fdt);
  Handoff->Framebuffer = Framebuffer &&
                         ReadCell (Fdt, Chosen, "atag,videolfb-fb_base_h", 0) &&
                         ReadCell (Fdt, Chosen, "atag,videolfb-fb_base_l", TB375FC_FRAMEBUFFER) &&
                         ReadCell (Fdt, Chosen, "atag,videolfb-vramSize", 0x3E90000);
  Handoff->Ramoops = Ramoops;
  return TRUE;
}

#if TB375FC_UFS_SNAPSHOT
CONST CHAR8 *
UfsLinkStatus (IN CONST LK_HANDOFF *Handoff, OUT CHAR8 *Snapshot, IN UINTN SnapshotSize)
{
  CONST VOID *Fdt = Handoff->Fdt;
  INT32 Node = FdtPathOffset (Fdt, "/soc/ufshci@112b0000");
  INT32 Length;
  CONST UINT32 *Reg;
  CONST UINTN Base = 0x112B0000;
  UINT32 Version, Status, Enable, TransferDoorbell, TaskDoorbell;

  Snapshot[0] = '\0';
  if (Node < 0) {
    return "UFS HCI INVALID";
  }

  Reg = FdtGetProp (Fdt, Node, "reg", &Length);
  if (Reg == NULL || Length < 16 || ReadPair (Reg) != 0x112B0000 ||
      ReadPair (Reg + 2) != 0x3000) {
    return "UFS HCI INVALID";
  }

  Version = MmioRead32 (Base + 0x08);
  if (Version == 0 || Version == MAX_UINT32) {
    return "UFS HCI INVALID";
  }
  Status = MmioRead32 (Base + 0x30);
  Enable = MmioRead32 (Base + 0x34);
  TransferDoorbell = MmioRead32 (Base + 0x58);
  TaskDoorbell = MmioRead32 (Base + 0x78);
  AsciiSPrint (Snapshot, SnapshotSize,
               "TB375FC: UFS VER=%08x HW=%08x CAP=%08x REF=%08x XO=%08x HCE=%08x HCS=%08x "
               "IE=%08x UTRLDBR=%08x UTRLRSR=%08x UTMRLDBR=%08x UTMRLRSR=%08x\r\n",
               Version, MmioRead32 (Base + 0x2240), MmioRead32 (Base), MmioRead32 (Base + 0x144),
               MmioRead32 (Base + 0x140), Enable, Status, MmioRead32 (Base + 0x24),
               TransferDoorbell, MmioRead32 (Base + 0x60), TaskDoorbell, MmioRead32 (Base + 0x80));
  if ((Enable & BIT0) == 0) {
    return "UFS HCI OFF";
  }
  if ((Status & BIT0) == 0) {
    return "UFS LINK OFF";
  }
  if (TransferDoorbell != 0 || TaskDoorbell != 0) {
    return "UFS HCI BUSY";
  }

  return "UFS HCI IDLE";
}
#endif

#if TB375FC_UART_LOOPBACK
BOOLEAN
IsLkUart0 (IN CONST LK_HANDOFF *Handoff)
{
  CONST VOID *Fdt = Handoff->Fdt;
  INT32 Node = FdtPathOffset (Fdt, "/soc/serial@11001000");
  INT32 Length;
  CONST CHAR8 *Compatible;
  CONST UINT32 *Reg;

  if (Node < 0) {
    return FALSE;
  }

  Compatible = FdtGetProp (Fdt, Node, "compatible", &Length);
  if (Compatible == NULL || Length != sizeof ("mediatek,mt6577-uart") ||
      Compatible[Length - 1] != '\0' || AsciiStrCmp (Compatible, "mediatek,mt6577-uart") != 0) {
    return FALSE;
  }

  Reg = FdtGetProp (Fdt, Node, "reg", &Length);
  return Reg != NULL && Length == 16 && ReadPair (Reg) == 0x11001000 &&
         ReadPair (Reg + 2) == 0x1000;
}
#endif
