// SPDX-License-Identifier: BSD-2-Clause-Patent
#include "Handoff.h"

// Five columns, seven rows, enough for the diagnostic labels below.
STATIC CONST UINT8 Glyphs[26][7] = {
  ['A' - 'A'] = { 14, 17, 17, 31, 17, 17, 17 },
  ['B' - 'A'] = { 30, 17, 17, 30, 17, 17, 30 },
  ['C' - 'A'] = { 14, 17, 16, 16, 16, 17, 14 },
  ['D' - 'A'] = { 30, 17, 17, 17, 17, 17, 30 },
  ['E' - 'A'] = { 31, 16, 16, 30, 16, 16, 31 },
  ['F' - 'A'] = { 31, 16, 16, 30, 16, 16, 16 },
  ['H' - 'A'] = { 17, 17, 17, 31, 17, 17, 17 },
  ['I' - 'A'] = { 31, 4, 4, 4, 4, 4, 31 },
  ['K' - 'A'] = { 17, 18, 20, 24, 20, 18, 17 },
  ['P' - 'A'] = { 30, 17, 17, 30, 16, 16, 16 },
  ['L' - 'A'] = { 16, 16, 16, 16, 16, 16, 31 },
  ['N' - 'A'] = { 17, 25, 25, 21, 19, 19, 17 },
  ['O' - 'A'] = { 14, 17, 17, 17, 17, 17, 14 },
  ['R' - 'A'] = { 30, 17, 17, 30, 20, 18, 17 },
  ['S' - 'A'] = { 15, 16, 16, 14, 1, 1, 30 },
  ['T' - 'A'] = { 31, 4, 4, 4, 4, 4, 4 },
  ['U' - 'A'] = { 17, 17, 17, 17, 17, 17, 14 },
  ['V' - 'A'] = { 17, 17, 17, 17, 17, 10, 4 },
  ['X' - 'A'] = { 17, 17, 10, 4, 10, 17, 17 },
  ['Y' - 'A'] = { 17, 17, 10, 4, 4, 4, 4 },
};

STATIC VOID
Fill (UINTN X, UINTN Y, UINTN Width, UINTN Height, UINT32 Color)
{
  volatile UINT32 *Pixels = (volatile UINT32 *)TB375FC_FRAMEBUFFER;
  UINTN Row, Column;

  for (Row = Y; Row < Y + Height; Row++) {
    for (Column = X; Column < X + Width; Column++) {
      Pixels[Row * TB375FC_WIDTH + Column] = Color;
    }
  }
}

STATIC VOID
DrawText (CONST CHAR8 *Text, UINTN X, UINTN Y, UINTN Scale)
{
  UINTN Row, Column;

  for (; *Text != '\0'; Text++, X += 6 * Scale) {
    if (*Text == ' ') {
      continue;
    }

    for (Row = 0; Row < 7; Row++) {
      for (Column = 0; Column < 5; Column++) {
        if ((Glyphs[*Text - 'A'][Row] & (16U >> Column)) != 0) {
          Fill (X + Column * Scale, Y + Row * Scale, Scale, Scale, 0xFFFFFFFF);
        }
      }
    }
  }
}

BOOLEAN
ProbeFramebuffer (VOID)
{
  volatile UINT32 *Pixel = (volatile UINT32 *)TB375FC_FRAMEBUFFER;
  UINT32 Saved = *Pixel;
  UINT32 Test = Saved ^ 1;
  BOOLEAN Passed;

  *Pixel = Test;
  __asm__ volatile ("dsb sy" ::: "memory");
  Passed = *Pixel == Test;
  *Pixel = Saved;
  __asm__ volatile ("dsb sy" ::: "memory");
  return Passed;
}

BOOLEAN
DrawCheckpoint (IN BOOLEAN Passed)
{
  CONST UINTN Y = TB375FC_HEIGHT / 2 - 200;
  CONST UINT32 Color = Passed ? 0xFF08784A : 0xFFAA2424;
  volatile CONST UINT32 *Pixels = (volatile CONST UINT32 *)TB375FC_FRAMEBUFFER;

  Fill (0, Y, TB375FC_WIDTH, 400, Color);
  DrawText ("UEFI DXE", 184, Y + 44, 14);
  DrawText (Passed ? "BOOT SERVICES OK" : "BOOT SERVICES FAIL", 184, Y + 190, 18);
  __asm__ volatile ("dsb sy" ::: "memory");
  return Pixels[Y * TB375FC_WIDTH] == Color &&
         Pixels[(Y + 399) * TB375FC_WIDTH + TB375FC_WIDTH - 1] == Color;
}

#if TB375FC_UFS_SNAPSHOT || TB375FC_UART_LOOPBACK
VOID
DrawProbeStatus (IN CONST CHAR8 *Status)
{
  CONST UINTN Y = TB375FC_HEIGHT / 2 + 220;
  Fill (0, Y, TB375FC_WIDTH, 155, 0xFF143452);
  DrawText (Status, 184, Y + 35, 11);
  __asm__ volatile ("dsb sy" ::: "memory");
}
#endif
