// SPDX-License-Identifier: BSD-2-Clause-Patent
#include "Handoff.h"

#if TB375FC_BUTTONS
#include <Library/IoLib.h>
#include <Library/ResetSystemLib.h>
#include <Library/TimerLib.h>

#define KEYPAD_MEM 0x1C00E004
#define WDT_RESTART 0x1C00A008
#define POLL_100NS 250000
#define SECOND_NS 1000000000ULL
#define KEY_UP BIT0
#define KEY_DOWN BIT1
#define KEY_POWER BIT2

STATIC EFI_BOOT_SERVICES *mBoot;
STATIC EFI_EVENT mPoll;
STATIC EFI_INPUT_KEY mQueue[32];
STATIC UINTN mFirst, mCount;
STATIC BOOLEAN mRamoops, mArmed, mIdleSent, mTyped;
STATIC UINT8 mPrevious, mStable, mRepeats;
STATIC UINT64 mStart, mLastInput, mLastFeed;

STATIC BOOLEAN
SampleButtons (UINT8 *Keys)
{
  UINT8 Pmic;
  UINT32 Keypad;

  if (!ReadPmic (4, 0x1E, &Pmic) || Pmic == 0xFF) {
    return FALSE;
  }

  Keypad = MmioRead32 (KEYPAD_MEM);
  *Keys = ((Pmic & BIT3) == 0 ? KEY_UP : 0) |
          ((Keypad & BIT0) == 0 ? KEY_DOWN : 0) |
          ((Pmic & BIT1) == 0 ? KEY_POWER : 0);
  return TRUE;
}

STATIC EFI_STATUS EFIAPI
ResetInput (EFI_SIMPLE_TEXT_INPUT_PROTOCOL *This, BOOLEAN ExtendedVerification)
{
  EFI_TPL Previous = mBoot->RaiseTPL (TPL_NOTIFY);
  mCount = 0;
  mArmed = FALSE;
  mRepeats = 0;
  mBoot->RestoreTPL (Previous);
  return EFI_SUCCESS;
}

STATIC EFI_STATUS EFIAPI
ReadInput (EFI_SIMPLE_TEXT_INPUT_PROTOCOL *This, EFI_INPUT_KEY *Key)
{
  EFI_TPL Previous = mBoot->RaiseTPL (TPL_NOTIFY);
  EFI_STATUS Status = EFI_NOT_READY;

  DecodeKeyboard ();
  if (mCount != 0) {
    *Key = mQueue[mFirst];
    mFirst = (mFirst + 1) % ARRAY_SIZE (mQueue);
    mCount--;
    Status = EFI_SUCCESS;
  }
  mBoot->RestoreTPL (Previous);
  return Status;
}

STATIC VOID EFIAPI
WaitInput (EFI_EVENT Event, VOID *Context)
{
  DecodeKeyboard ();
  if (mCount != 0) {
    mBoot->SignalEvent (Event);
  }
}

STATIC EFI_SIMPLE_TEXT_INPUT_PROTOCOL mInput = { ResetInput, ReadInput, NULL };

STATIC VOID
AddKey (UINT16 ScanCode, CHAR16 Character)
{
  if (mCount < ARRAY_SIZE (mQueue)) {
    EFI_INPUT_KEY *Key = &mQueue[(mFirst + mCount++) % ARRAY_SIZE (mQueue)];

    Key->ScanCode = ScanCode;
    Key->UnicodeChar = Character;
  }
}

STATIC VOID
Queue (UINT8 Key)
{
  AddKey (Key == KEY_UP ? SCAN_UP : Key == KEY_DOWN ? SCAN_DOWN : SCAN_NULL,
          Key == KEY_POWER ? CHAR_CARRIAGE_RETURN : 0);
}

// From the keyboard, at TPL_NOTIFY
VOID
QueueKey (UINT16 ScanCode, CHAR16 Character)
{
  mLastInput = GetTimeInNanoSecond (GetPerformanceCounter () - mStart);
  mTyped = TRUE;
  AddKey (ScanCode, Character);
}

STATIC VOID EFIAPI
PollButtons (EFI_EVENT Event, VOID *Context)
{
  UINT64 Now = GetTimeInNanoSecond (GetPerformanceCounter () - mStart);
  UINT8 Sample, Edge;

  // Reload the already configured LK watchdog only while someone may choose.
  if (!mIdleSent && Now - mLastFeed >= 2 * SECOND_NS) {
    MmioWrite32 (WDT_RESTART, 0x1971);
    mLastFeed = Now;
  }
  if (SampleButtons (&Sample)) {
    if (Sample != mPrevious) {
      mPrevious = Sample;
      mRepeats = 0;
    } else if (mRepeats < 2 && ++mRepeats == 2) {
      Edge = Sample & ~mStable;
      mStable = Sample;
      if (Sample == 0) {
        mArmed = TRUE;
      } else if (mArmed && Sample == Edge &&
                 (Edge == KEY_UP || Edge == KEY_DOWN || Edge == KEY_POWER)) {
        mArmed = FALSE;
        mLastInput = Now;
        Queue (Edge);
        Report (Edge == KEY_UP ? "TB375FC: BUTTON VOL UP\r\n" :
                Edge == KEY_DOWN ? "TB375FC: BUTTON VOL DOWN\r\n" :
                "TB375FC: BUTTON POWER\r\n", mRamoops);
      }
    }
  }
  PollKeyboard ();
  // GRUB cancels its own countdown on interaction. Do not let the tablet sit
  // in the menu: restart it after 2 minutes, 1 minute from the last button, or
  // 10 minutes from the last key, as someone may be editing an entry.
  if (!mIdleSent && Now - mLastInput >= (mTyped ? 600 : mLastInput != 0 ? 60 : 120) * SECOND_NS) {
    mIdleSent = TRUE;
    Report ("TB375FC: BUTTON TEST IDLE EXIT\r\n", mRamoops);
#if TB375FC_ARCH_BOOT
    ResetWarm ();
#else
    Queue (KEY_POWER);
#endif
  }
}

EFI_STATUS
StartButtons (EFI_BOOT_SERVICES *Boot, BOOLEAN Ramoops, EFI_SIMPLE_TEXT_INPUT_PROTOCOL **Input)
{
  EFI_STATUS Status;
  UINT8 Keys;

  mBoot = Boot;
  mRamoops = Ramoops;
  StartKeyboard (Boot);
  if (!SampleButtons (&Keys)) {
    Report ("TB375FC: BUTTON PMIF INITIAL READ FAILED\r\n", Ramoops);
  }
  Status = Boot->CreateEvent (EVT_NOTIFY_WAIT, TPL_NOTIFY, WaitInput, NULL, &mInput.WaitForKey);
  if (EFI_ERROR (Status)) {
    return Status;
  }
  Status = Boot->CreateEvent (EVT_TIMER | EVT_NOTIFY_SIGNAL, TPL_NOTIFY, PollButtons, NULL, &mPoll);
  if (!EFI_ERROR (Status)) {
    mStart = GetPerformanceCounter ();
    Status = Boot->SetTimer (mPoll, TimerPeriodic, POLL_100NS);
  }
  if (EFI_ERROR (Status)) {
    StopButtons ();
    return Status;
  }
  *Input = &mInput;
  return EFI_SUCCESS;
}

VOID
StopButtons (VOID)
{
  if (mPoll != NULL) {
    // This also runs at ExitBootServices, so leave the memory map alone.
    mBoot->SetTimer (mPoll, TimerCancel, 0);
    mPoll = NULL;
    Report (KeyboardStatus (), mRamoops);
    StopKeyboard ();
  }
}
#endif
