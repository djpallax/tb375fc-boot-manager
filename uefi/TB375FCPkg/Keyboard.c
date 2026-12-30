// SPDX-License-Identifier: BSD-2-Clause-Patent
// The Lenovo keyboard cover, for the menu and the editor of GRUB.
//
// It has one data wire: UART3 receives from it at 921600 baud, and a GPIO lets
// the transmitter onto the wire. A frame is
//
//   55 x8 | 25 | cmd | e(len) | e(payload[len]) | e(sum) | 2C | 55 x4
//
// where e() turns a byte into two symbols, one per nibble, from one of eight
// rows that the sender picks for each frame. The rows share no symbols. sum is
// that of all bytes from the 25 up to it.
#ifndef TB375FC_KEYBOARD_TEST
#include "Handoff.h"
#if TB375FC_BUTTONS && !TB375FC_QEMU
#define TB375FC_KEYBOARD 1
#include <Library/BaseMemoryLib.h>
#include <Library/IoLib.h>
#include <Library/TimerLib.h>
#include <Protocol/HardwareInterrupt.h>
#endif
#endif

#if TB375FC_KEYBOARD
#define UART        0x11004000
#define UART_IRQ    (253 + 32)
#define UART_REG(n) (UART + 4 * (n))
#define PERI_CG     0x11036000
#define PERI_UART3  BIT3
#define UART3_PAD   (PERI_CG + 0x50)  // connects the UART to its pins
#define UART3_PAD_ON BIT4
#define PIO         0x10005000
#define IOCFG_RX    0x11B20000
#define IOCFG_PLUG  0x11EA0000

#define VTP         5, 0x1C87   // 3.3 V of the MT6368 that feeds the keyboard

#define PIN_PLUG    26  // low while a keyboard is attached
#define PIN_WAKE    40  // listens to the wire too
#define PIN_POWER   61
#define PIN_TX_GATE 71
#define PIN_RX      180
#define PIN_TX      181
#define MODE_GPIO   0
#define MODE_UART3  2

#define CMD_KEYS    0x61
#define CMD_MEDIA   0x62  // two consumer usages
#define USAGE_BACK  0x224 // the key in the place of Esc
#define CMD_GENERAL 0x92
#define MAX_FRAME   (2 + 2 * (128 + 2))

STATIC CONST UINT8 mRows[8][16] = {
  { 0xe8, 0x39, 0x10, 0xbd, 0x3a, 0xa5, 0xc0, 0xa9, 0xd3, 0x35, 0xe0, 0xeb, 0xb0, 0x19, 0xed, 0x1f },
  { 0xd1, 0xd5, 0xe6, 0xbc, 0xd4, 0xcc, 0xf9, 0xce, 0xd0, 0xfb, 0xe5, 0xa1, 0xb1, 0xfd, 0x13, 0x1e },
  { 0xc6, 0xca, 0xa4, 0x11, 0xf6, 0xbf, 0xee, 0xdc, 0xd2, 0xda, 0xf3, 0xa2, 0xcb, 0x1c, 0xc8, 0x18 },
  { 0x33, 0x3f, 0xe3, 0xab, 0x38, 0xbb, 0xc3, 0xd8, 0xd6, 0x12, 0xb3, 0x30, 0xe2, 0x32, 0xa0, 0x1d },
  { 0xde, 0xac, 0xe9, 0xae, 0xf1, 0xba, 0xc4, 0xe7, 0xcf, 0xec, 0xea, 0xb4, 0xf4, 0xfe, 0x14, 0xb2 },
  { 0x3d, 0x3b, 0xdd, 0xb7, 0xef, 0xb8, 0xc5, 0xcd, 0xaa, 0xdf, 0xbe, 0x37, 0xf5, 0xf8, 0xaf, 0x3c },
  { 0x34, 0x3e, 0xa7, 0xad, 0xb5, 0x16, 0x1a, 0xfc, 0xe4, 0xb6, 0xff, 0xc2, 0x36, 0xd7, 0xc9, 0x1b },
  { 0x17, 0xf0, 0xfa, 0xa8, 0xa3, 0xb9, 0xc7, 0xf2, 0x31, 0xd9, 0xe1, 0x15, 0xf7, 0xdb, 0xa6, 0xc1 },
};

// US layout: usage 0x1E to 0x27 and 0x2C to 0x38, plain and with shift
STATIC CONST CHAR8 mDigits[2][11] = { "1234567890", "!@#$%^&*()" };
STATIC CONST CHAR8 mSymbols[2][14] = { " -=[]\\\\;'`,./", " _+{}||:\"~<>?" };
// usage 0x49 to 0x52
STATIC CONST UINT8 mScan[] = {
  SCAN_INSERT, SCAN_HOME, SCAN_PAGE_UP, SCAN_DELETE, SCAN_END, SCAN_PAGE_DOWN,
  SCAN_RIGHT, SCAN_LEFT, SCAN_DOWN, SCAN_UP
};

STATIC struct {
  BOOLEAN Started, Attached, Ready, Seen, Woken, Caps, Interrupts;
  BOOLEAN InFrame, Back;
  UINT8 Debounce, PowerTicks, WakeTicks, WakeTries;
  UINT8 Keys[7];             // modifiers and six usages, as last reported
  UINT8 RepeatUsage, RepeatTicks, Repeats;
  UINT8 Frame[MAX_FRAME];
  UINTN FrameLength;
  UINT8 SilentTicks, Restarts;
  BOOLEAN SupplyWasOff;
  UINT32 GateWasOff, OldPad;
  UINT8 Mode[6], Direction[6], Output[6];
} mKeyboard;

// Filled with interrupts masked, by the interrupt and by the poll
STATIC volatile UINT8 mRing[1024];
STATIC volatile UINT32 mHead, mTail;

STATIC CONST UINT8 mPins[6] = { PIN_PLUG, PIN_WAKE, PIN_POWER, PIN_TX_GATE, PIN_RX, PIN_TX };

STATIC UINT32
PinMode (UINT8 Pin)
{
  return (MmioRead32 (PIO + 0x300 + 0x10 * (Pin / 8)) >> (4 * (Pin % 8))) & 0xF;
}

STATIC VOID
SetPinMode (UINT8 Pin, UINT32 Mode)
{
  UINTN Register = PIO + 0x300 + 0x10 * (Pin / 8);
  UINTN Shift = 4 * (Pin % 8);

  MmioWrite32 (Register, (MmioRead32 (Register) & ~(0xFU << Shift)) | (Mode << Shift));
}

// Bank 0 is the direction, 0x100 the output and 0x200 the input.
STATIC UINT32
PinBit (UINTN Bank, UINT8 Pin)
{
  return (MmioRead32 (PIO + Bank + 0x10 * (Pin / 32)) >> (Pin % 32)) & 1;
}

STATIC VOID
SetPinBit (UINTN Bank, UINT8 Pin, UINT32 Value)
{
  // The registers after each one set and clear its bits.
  MmioWrite32 (PIO + Bank + 0x10 * (Pin / 32) + (Value ? 4 : 8), 1U << (Pin % 32));
}

STATIC VOID
Drain (VOID)
{
  UINTN Limit = 256;

  while (Limit-- != 0 && (MmioRead32 (UART_REG (5)) & BIT0) != 0) {
    UINT8 Byte = (UINT8)MmioRead32 (UART_REG (0));
    UINT32 Next = (mHead + 1) % ARRAY_SIZE (mRing);

    if (Next != mTail) {
      mRing[mHead] = Byte;
      mHead = Next;
    }
  }
}

#ifdef TB375FC_KEYBOARD_TEST
#define DrainMasked Drain
#else
STATIC EFI_BOOT_SERVICES *mBoot;
STATIC EFI_HARDWARE_INTERRUPT_PROTOCOL *mInterrupt;
STATIC volatile UINT32 mInterruptCount;

// Read what is there without waiting for the interrupt: GRUB asks for a key
// all the time, so the keyboard works even if the interrupt does not.
STATIC VOID
DrainMasked (VOID)
{
  EFI_TPL Previous = mBoot->RaiseTPL (TPL_HIGH_LEVEL);
  Drain ();
  mBoot->RestoreTPL (Previous);
}
#endif

STATIC VOID
SetupUart (VOID)
{
  mKeyboard.GateWasOff = MmioRead32 (PERI_CG + 0x10) & PERI_UART3;
  MmioWrite32 (PERI_CG + 0x28, PERI_UART3);
  mKeyboard.OldPad = MmioRead32 (UART3_PAD);
  MmioWrite32 (UART3_PAD, (mKeyboard.OldPad & ~BIT0) | UART3_PAD_ON);
  MmioWrite32 (UART_REG (1), 0);
  MmioWrite32 (UART_REG (3), 0x03);         // 8N1
  MmioWrite32 (UART_REG (4), 0);
  MmioWrite32 (UART_REG (9), 3);            // 26 MHz / 28.2 = 921600
  MmioWrite32 (UART_REG (3), 0x83);
  MmioWrite32 (UART_REG (0), 1);
  MmioWrite32 (UART_REG (1), 0);
  MmioWrite32 (UART_REG (3), 0x03);
  MmioWrite32 (UART_REG (10), 27);
  MmioWrite32 (UART_REG (11), 12);
  MmioWrite32 (UART_REG (21), 5);
  MmioWrite32 (UART_REG (22), 0);
  MmioWrite32 (UART_REG (2), 0x47);         // FIFOs on and empty
}

STATIC VOID
SendWake (VOID)
{
  // Tell the keyboard that the host is awake: general command, "sleep" off.
  STATIC CONST UINT8 Payload[] = { 2, 1, 0 };
  UINT8 Frame[8 + 2 + 2 * (ARRAY_SIZE (Payload) + 2) + 1 + 4];
  UINTN Length = 0, Index;
  UINT8 Sum = 0;

  while (Length < 8) {
    Frame[Length++] = 0x55;
  }
  Frame[Length++] = 0x25;
  Frame[Length++] = CMD_GENERAL;
  Frame[Length++] = mRows[0][15];
  Frame[Length++] = mRows[0][15 - ARRAY_SIZE (Payload)];
  for (Index = 0; Index < ARRAY_SIZE (Payload); Index++) {
    Frame[Length++] = mRows[0][15 - (Payload[Index] >> 4)];
    Frame[Length++] = mRows[0][15 - (Payload[Index] & 0xF)];
  }
  for (Index = 8; Index < Length; Index++) {
    Sum = (UINT8)(Sum + Frame[Index]);
  }
  Frame[Length++] = mRows[0][15 - (Sum >> 4)];
  Frame[Length++] = mRows[0][15 - (Sum & 0xF)];
  Frame[Length++] = 0x2C;
  while (Length < sizeof (Frame)) {
    Frame[Length++] = 0x55;
  }

  // The frame fits in the transmit FIFO.
  SetPinBit (0x100, PIN_TX_GATE, 1);
  MicroSecondDelay (450);
  for (Index = 0; Index < Length; Index++) {
    MmioWrite32 (UART_REG (0), Frame[Index]);
  }
  for (Index = 0; Index < 200 && (MmioRead32 (UART_REG (5)) & BIT6) == 0; Index++) {
    MicroSecondDelay (5);
  }
  SetPinBit (0x100, PIN_TX_GATE, 0);
}

STATIC VOID
Emit (UINT8 Usage, UINT8 Modifiers)
{
  UINTN Shift = (Modifiers & 0x22) != 0;
  BOOLEAN Control = (Modifiers & 0x11) != 0;
  UINT16 Scan = 0;
  CHAR16 Character = 0;

  if (Usage >= 0x04 && Usage <= 0x1D) {
    Character = Control ? Usage - 3 :
                ((Shift != 0) != mKeyboard.Caps ? L'A' : L'a') + Usage - 4;
  } else if (Usage >= 0x1E && Usage <= 0x27) {
    Character = mDigits[Shift][Usage - 0x1E];
  } else if (Usage == 0x28 || Usage == 0x58) {
    Character = L'\r';
  } else if (Usage == 0x29) {
    Scan = SCAN_ESC;
  } else if (Usage == 0x2A) {
    Character = L'\b';
  } else if (Usage == 0x2B) {
    Character = L'\t';
  } else if (Usage >= 0x2C && Usage <= 0x38) {
    Character = mSymbols[Shift][Usage - 0x2C];
  } else if (Usage == 0x39) {
    mKeyboard.Caps = !mKeyboard.Caps;
  } else if (Usage >= 0x3A && Usage <= 0x45) {
    Scan = SCAN_F1 + Usage - 0x3A;
  } else if (Usage >= 0x49 && Usage <= 0x52) {
    Scan = mScan[Usage - 0x49];
  }
  if (Scan != 0 || Character != 0) {
    QueueKey (Scan, Character);
  }
}

STATIC VOID
HandleKeys (CONST UINT8 *Report)
{
  UINTN Index, Old;

  for (Index = 1; Index < 7; Index++) {
    if (Report[Index] < 4) {
      continue;             // none, or too many keys at once
    }
    for (Old = 1; Old < 7 && mKeyboard.Keys[Old] != Report[Index]; Old++) {
    }
    if (Old == 7) {
      mKeyboard.RepeatUsage = Report[Index];
      mKeyboard.RepeatTicks = 0;
      mKeyboard.Repeats = 0;
      Emit (Report[Index], Report[0]);
    }
  }
  for (Index = 1; Index < 7 && Report[Index] != mKeyboard.RepeatUsage; Index++) {
  }
  if (Index == 7) {
    mKeyboard.RepeatUsage = 0;
  }
  CopyMem (mKeyboard.Keys, Report, sizeof (mKeyboard.Keys));
}

STATIC INTN
Symbol (CONST UINT8 *Row, UINT8 Byte)
{
  INTN Index;

  for (Index = 0; Index < 16; Index++) {
    if (Row[Index] == Byte) {
      return 15 - Index;
    }
  }
  return -1;
}

STATIC VOID
HandleFrame (VOID)
{
  UINT8 Message[MAX_FRAME / 2];
  CONST UINT8 *Symbols = &mKeyboard.Frame[2];
  UINTN Count = (mKeyboard.FrameLength - 2) / 2, Row, Index;
  UINT8 Sum = 0;

  if (mKeyboard.FrameLength < 6 || mKeyboard.FrameLength % 2 != 0) {
    return;
  }
  for (Row = 0; Row < ARRAY_SIZE (mRows) && Symbol (mRows[Row], Symbols[0]) < 0; Row++) {
  }
  if (Row == ARRAY_SIZE (mRows)) {
    return;
  }
  for (Index = 0; Index < Count; Index++) {
    INTN High = Symbol (mRows[Row], Symbols[2 * Index]);
    INTN Low = Symbol (mRows[Row], Symbols[2 * Index + 1]);

    if (High < 0 || Low < 0) {
      return;
    }
    Message[Index] = (UINT8)(High << 4 | Low);
  }
  for (Index = 0; Index < mKeyboard.FrameLength - 2; Index++) {
    Sum = (UINT8)(Sum + mKeyboard.Frame[Index]);
  }
  if (Message[0] != Count - 2 || Message[Count - 1] != Sum) {
    return;
  }

  if (mKeyboard.Frame[1] == CMD_GENERAL) {
    return;                 // the echo of our own frame
  }
  mKeyboard.Seen = TRUE;
  if (mKeyboard.Frame[1] == CMD_GENERAL + 1 && Message[0] >= 1 && Message[1] == 2) {
    mKeyboard.Woken = TRUE;     // the reply to SendWake
  } else if (mKeyboard.Frame[1] == CMD_KEYS && Message[0] >= 7) {
    HandleKeys (&Message[1]);
  } else if (mKeyboard.Frame[1] == CMD_MEDIA && Message[0] >= 4) {
    BOOLEAN Back = (Message[1] | Message[2] << 8) == USAGE_BACK || (Message[3] | Message[4] << 8) == USAGE_BACK;

    if (Back && !mKeyboard.Back) {
      QueueKey (SCAN_ESC, 0);
    }
    mKeyboard.Back = Back;
  }
}

// Decode what has come in. Call this at TPL_NOTIFY.
VOID
DecodeKeyboard (VOID)
{
  if (!mKeyboard.Ready) {
    return;
  }
  DrainMasked ();
  while (mTail != mHead) {
    UINT8 Byte = mRing[mTail];

    mTail = (mTail + 1) % ARRAY_SIZE (mRing);
    if (Byte == 0x55) {
      continue;             // padding, and no symbol has this value
    }
    if (Byte == 0x25 || Byte == 0x26) {
      mKeyboard.InFrame = TRUE;
      mKeyboard.FrameLength = 0;
    } else if (!mKeyboard.InFrame) {
      continue;
    } else if (Byte == 0x2C) {
      mKeyboard.InFrame = FALSE;
      HandleFrame ();
      continue;
    } else if (mKeyboard.FrameLength == sizeof (mKeyboard.Frame)) {
      mKeyboard.InFrame = FALSE;
      continue;
    }
    mKeyboard.Frame[mKeyboard.FrameLength++] = Byte;
  }
}

STATIC VOID
Detach (VOID)
{
  MmioWrite32 (UART_REG (1), 0);
  SetPinMode (PIN_RX, MODE_GPIO);
  SetPinBit (0x100, PIN_TX_GATE, 0);
  SetPinBit (0x100, PIN_POWER, 0);
  mKeyboard.Attached = FALSE;
  mKeyboard.Ready = FALSE;
  mKeyboard.RepeatUsage = 0;
}

// Every 25 ms, at TPL_NOTIFY
VOID
PollKeyboard (VOID)
{
  BOOLEAN Attached;

  if (!mKeyboard.Started) {
    return;
  }
  Attached = PinBit (0x200, PIN_PLUG) == 0;
  if (Attached == mKeyboard.Attached) {
    mKeyboard.Debounce = 0;
  } else if (++mKeyboard.Debounce == 4) {
    mKeyboard.Debounce = 0;
    if (Attached) {
      mKeyboard.Attached = TRUE;
      mKeyboard.PowerTicks = 0;
      SetPinBit (0x100, PIN_POWER, 1);
    } else {
      Detach ();
    }
    return;
  }
  if (!mKeyboard.Attached) {
    return;
  }
  if (!mKeyboard.Ready) {
    // Its supply needs 30 ms before the wire goes to the UART.
    if (++mKeyboard.PowerTicks == 2) {
      mKeyboard.Seen = mKeyboard.Woken = mKeyboard.InFrame = FALSE;
      mKeyboard.WakeTicks = mKeyboard.WakeTries = 0;
      ZeroMem (mKeyboard.Keys, sizeof (mKeyboard.Keys));
      SetPinMode (PIN_RX, MODE_UART3);
      MmioWrite32 (UART_REG (2), 0x43);
      mTail = mHead;
      mKeyboard.Ready = TRUE;
      if (mKeyboard.Interrupts) {
        MmioWrite32 (UART_REG (1), 1);
      }
    }
    return;
  }

  DecodeKeyboard ();
  // It takes 1.2 s to start. Switch it off and on if nothing comes.
  if (!mKeyboard.Seen && ++mKeyboard.SilentTicks == 100) {
    mKeyboard.SilentTicks = 0;
    if (mKeyboard.Restarts++ < 5) {
      Detach ();
      return;
    }
  }
  if (mKeyboard.Seen && !mKeyboard.Woken && mKeyboard.WakeTries < 5 && mKeyboard.WakeTicks++ % 8 == 0) {
    mKeyboard.WakeTries++;
    SendWake ();
  }
  // Repeat the keys that move or erase, but not for ever: the report that
  // releases one could be lost.
  if ((mKeyboard.RepeatUsage == 0x2A || (mKeyboard.RepeatUsage >= 0x4B && mKeyboard.RepeatUsage <= 0x52)) &&
      ++mKeyboard.RepeatTicks >= 20 && mKeyboard.Repeats < 100) {
    mKeyboard.RepeatTicks -= 2;
    mKeyboard.Repeats++;
    Emit (mKeyboard.RepeatUsage, 0);
  }
}

#ifndef TB375FC_KEYBOARD_TEST
STATIC VOID EFIAPI
KeyboardInterrupt (HARDWARE_INTERRUPT_SOURCE Source, EFI_SYSTEM_CONTEXT Context)
{
  mInterruptCount++;
  MmioRead32 (UART_REG (2));
  Drain ();
  mInterrupt->EndOfInterrupt (mInterrupt, Source);
}
#endif

VOID
StartKeyboard (EFI_BOOT_SERVICES *Boot)
{
  UINTN Index;
  UINT8 Supply;

  ZeroMem (&mKeyboard, sizeof (mKeyboard));
  for (Index = 0; Index < ARRAY_SIZE (mPins); Index++) {
    mKeyboard.Mode[Index] = (UINT8)PinMode (mPins[Index]);
    mKeyboard.Direction[Index] = (UINT8)PinBit (0, mPins[Index]);
    mKeyboard.Output[Index] = (UINT8)PinBit (0x100, mPins[Index]);
  }

  // LK leaves the supply off
  if (ReadPmic (VTP, &Supply) && (Supply & BIT0) == 0) {
    mKeyboard.SupplyWasOff = WritePmic (VTP, Supply | BIT0);
  }

  SetPinBit (0, PIN_PLUG, 0);
  SetPinMode (PIN_PLUG, MODE_GPIO);
  MmioOr32 (IOCFG_PLUG + 0x60, BIT13);      // input on
  // LK leaves this one driving the wire low, which silences the keyboard.
  SetPinBit (0, PIN_WAKE, 0);
  SetPinMode (PIN_WAKE, MODE_GPIO);
  SetPinBit (0x100, PIN_POWER, 0);
  SetPinBit (0, PIN_POWER, 1);
  SetPinMode (PIN_POWER, MODE_GPIO);
  SetPinBit (0x100, PIN_TX_GATE, 0);
  SetPinBit (0, PIN_TX_GATE, 1);
  SetPinMode (PIN_TX_GATE, MODE_GPIO);
  SetPinBit (0, PIN_RX, 0);
  SetPinMode (PIN_RX, MODE_GPIO);
  MmioOr32 (IOCFG_RX + 0x90, BIT12);
  MmioAnd32 (IOCFG_RX + 0xE0, ~BIT12);      // no pull
  MmioAnd32 (IOCFG_RX + 0xB0, ~BIT12);
  SetPinMode (PIN_TX, MODE_UART3);
  SetupUart ();
#ifndef TB375FC_KEYBOARD_TEST
  mBoot = Boot;
  if (!EFI_ERROR (Boot->LocateProtocol (&gHardwareInterruptProtocolGuid, NULL, (VOID **)&mInterrupt))) {
    mKeyboard.Interrupts = !EFI_ERROR (mInterrupt->RegisterInterruptSource (mInterrupt, UART_IRQ, KeyboardInterrupt));
  }
#endif
  mKeyboard.Started = TRUE;
}

// Give the pins and the clock back as LK left them.
VOID
StopKeyboard (VOID)
{
  UINTN Index;
  UINT8 Supply;

  if (!mKeyboard.Started) {
    return;
  }
  mKeyboard.Started = FALSE;
  Detach ();
#ifndef TB375FC_KEYBOARD_TEST
  if (mKeyboard.Interrupts) {
    mInterrupt->DisableInterruptSource (mInterrupt, UART_IRQ);
  }
#endif
  MmioWrite32 (UART3_PAD, mKeyboard.OldPad);
  if (mKeyboard.GateWasOff != 0) {
    MmioWrite32 (PERI_CG + 0x24, PERI_UART3);
  }
  for (Index = 0; Index < ARRAY_SIZE (mPins); Index++) {
    SetPinBit (0x100, mPins[Index], mKeyboard.Output[Index]);
    SetPinBit (0, mPins[Index], mKeyboard.Direction[Index]);
    SetPinMode (mPins[Index], mKeyboard.Mode[Index]);
  }
  if (mKeyboard.SupplyWasOff && ReadPmic (VTP, &Supply)) {
    WritePmic (VTP, Supply & ~BIT0);
  }
}

CONST CHAR8 *
KeyboardStatus (VOID)
{
  return !mKeyboard.Attached ? "TB375FC: KEYBOARD NOT ATTACHED\r\n" :
         !mKeyboard.Seen ? "TB375FC: KEYBOARD SILENT\r\n" :
#ifndef TB375FC_KEYBOARD_TEST
         mInterruptCount != 0 ? "TB375FC: KEYBOARD OK\r\n" :
#endif
         "TB375FC: KEYBOARD OK, POLLED\r\n";
}
#elif TB375FC_BUTTONS
VOID StartKeyboard (EFI_BOOT_SERVICES *Boot) { }
VOID StopKeyboard (VOID) { }
VOID PollKeyboard (VOID) { }
VOID DecodeKeyboard (VOID) { }
CONST CHAR8 *KeyboardStatus (VOID) { return "TB375FC: NO KEYBOARD IN QEMU\r\n"; }
#endif
