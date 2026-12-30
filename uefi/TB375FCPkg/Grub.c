// SPDX-License-Identifier: BSD-2-Clause-Patent
#include <Uefi.h>
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/TimerLib.h>
#include <Protocol/DevicePath.h>
#include <Protocol/FirmwareVolume2.h>
#include <Protocol/GraphicsOutput.h>
#include <Protocol/SimpleTextIn.h>
#include <Protocol/SimpleTextOut.h>
#include "Handoff.h"

#if TB375FC_GRUB
#define GRUB_FILE_GUID \
  { 0xa730cb96, 0x03d7, 0x42b4, { 0x93, 0xa5, 0xdc, 0xb2, 0xda, 0xa3, 0xfc, 0x84 } }
#define GRUB_DEVICE_NODE \
  { { HARDWARE_DEVICE_PATH, HW_VENDOR_DP, { sizeof (VENDOR_DEVICE_PATH), 0 } }, GRUB_FILE_GUID }
#define END_NODE \
  { END_DEVICE_PATH_TYPE, END_ENTIRE_DEVICE_PATH_SUBTYPE, { sizeof (EFI_DEVICE_PATH_PROTOCOL), 0 } }

STATIC EFI_GUID mGrubFile = GRUB_FILE_GUID;
#if TB375FC_REBOOT_DISPATCH
// The standalone GRUB contains its configuration in an uncompressed tar member.
// Find the only copy of a line in it, to change it without changing its size.
STATIC UINT8 *
FindSetting (UINT8 *Image, UINTN ImageSize, CONST CHAR8 *Line)
{
  CONST UINTN Length = AsciiStrLen (Line);
  UINT8 *Found = NULL;
  UINTN Offset;

  for (Offset = 0; Offset + Length <= ImageSize; Offset++) {
    if (Image[Offset] == '\n' && CompareMem (&Image[Offset], Line, Length) == 0) {
      if (Found != NULL) {
        return NULL;
      }
      Found = &Image[Offset];
    }
  }
  return Found;
}

STATIC BOOLEAN
SelectRecovery (UINT8 *Image, UINTN ImageSize)
{
  STATIC CONST CHAR8 Setting[] = "\nset tb375fc_bcb_recovery=0\n";
  UINT8 *Line = FindSetting (Image, ImageSize, Setting);

  if (Line == NULL) {
    return FALSE;
  }
  Line[sizeof (Setting) - 3] = '1';
  return TRUE;
}

STATIC BOOLEAN
SelectNext (UINT8 *Image, UINTN ImageSize, CONST CHAR8 *Entry)
{
  STATIC CONST CHAR8 Setting[] = "\nset tb375fc_next=\"\" #-------------------------------\n";
  UINT8 *Line = FindSetting (Image, ImageSize, Setting);
  UINTN Length = AsciiStrLen (Entry);

  // The entry takes the place of as many dashes.
  if (Line == NULL || Length > 31) {
    return FALSE;
  }
  Line += AsciiStrLen ("\nset tb375fc_next=\"");
  CopyMem (Line, Entry, Length);
  Line[Length] = '"';
  Line[Length + 1] = ' ';
  Line[Length + 2] = '#';
  return TRUE;
}
#endif
STATIC struct {
  VENDOR_DEVICE_PATH Device;
  EFI_DEVICE_PATH_PROTOCOL End;
} mGrubDevice = {
  GRUB_DEVICE_NODE,
  END_NODE
};
STATIC struct {
  VENDOR_DEVICE_PATH Device;
  EFI_DEVICE_PATH_PROTOCOL File;
  CHAR16 Name[9];
  EFI_DEVICE_PATH_PROTOCOL End;
} mGrubPath = {
  GRUB_DEVICE_NODE,
  { MEDIA_DEVICE_PATH, MEDIA_FILEPATH_DP, { sizeof (EFI_DEVICE_PATH_PROTOCOL) + 9 * sizeof (CHAR16), 0 } },
  L"grub.efi",
  END_NODE
};

#if !TB375FC_BUTTONS
STATIC EFI_STATUS EFIAPI
EmptyInputReset (EFI_SIMPLE_TEXT_INPUT_PROTOCOL *This, BOOLEAN ExtendedVerification)
{
  return EFI_SUCCESS;
}

STATIC EFI_STATUS EFIAPI
EmptyInputRead (EFI_SIMPLE_TEXT_INPUT_PROTOCOL *This, EFI_INPUT_KEY *Key)
{
  return EFI_NOT_READY;
}

STATIC VOID EFIAPI
EmptyInputWait (EFI_EVENT Event, VOID *Context)
{
}

STATIC EFI_SIMPLE_TEXT_INPUT_PROTOCOL mEmptyInput = {
  EmptyInputReset, EmptyInputRead, NULL
};
#endif

STATIC EFI_TEXT_STRING mGraphicsOutput;
STATIC EFI_GRAPHICS_OUTPUT_PROTOCOL_BLT mGopBlt;
STATIC CONST CHAR16 *CONST mMarkers[] = {
  L"TB375FC - Return to firmware",
  L"TB375FC GRUB ARCH READ OK",
  L"TB375FC GRUB KERNEL LOAD OK",
  L"TB375FC GRUB INITRD READ OK"
};
STATIC UINTN mMatched[ARRAY_SIZE (mMarkers)];

#if TB375FC_ARCH_BOOT || TB375FC_BUTTONS
STATIC BOOLEAN mRamoops;
STATIC CHAR8 mBootLine[256];
STATIC UINTN mBootLineLength;

STATIC VOID
RecordBootText (CHAR16 Character)
{
  if (Character == L'\r' || Character == L'\n') {
    mBootLine[mBootLineLength] = '\0';
    if (AsciiStrnCmp (mBootLine, "EFI stub:", 9) == 0 ||
        AsciiStrnCmp (mBootLine, "error:", 6) == 0 ||
        AsciiStrnCmp (mBootLine, "TB375FC GRUB ", 13) == 0) {
      Report (mBootLine, mRamoops);
      Report ("\r\n", mRamoops);
    }
    mBootLineLength = 0;
  } else if (Character >= L' ' && Character <= L'~' && mBootLineLength < sizeof (mBootLine) - 1) {
    mBootLine[mBootLineLength++] = (CHAR8)Character;
  }
}
#endif

STATIC EFI_STATUS EFIAPI
OpaqueFramebufferBlt (
  EFI_GRAPHICS_OUTPUT_PROTOCOL *Gop,
  EFI_GRAPHICS_OUTPUT_BLT_PIXEL *Buffer,
  EFI_GRAPHICS_OUTPUT_BLT_OPERATION Operation,
  UINTN SourceX,
  UINTN SourceY,
  UINTN DestinationX,
  UINTN DestinationY,
  UINTN Width,
  UINTN Height,
  UINTN Delta
  )
{
  UINT32 Line[TB375FC_WIDTH];
  UINT32 *Pixels = (UINT32 *)(UINTN)Gop->Mode->FrameBufferBase;
  CONST UINTN Stride = Gop->Mode->Info->PixelsPerScanLine;
  CONST UINTN Lines = Gop->Mode->Info->VerticalResolution;
  UINTN Row, Column;

  // LK scans out BGRA, while EFI text colors leave the reserved byte at zero.
  if (Operation == EfiBltVideoFill) {
    UINT32 Color;

    if (Buffer == NULL || Width == 0 || Height == 0 || DestinationX >= Stride ||
        Width > Stride - DestinationX || DestinationY >= Lines || Height > Lines - DestinationY) {
      return EFI_INVALID_PARAMETER;
    }
    Color = 0xFF000000 | (UINT32)Buffer->Red << 16 | (UINT32)Buffer->Green << 8 | Buffer->Blue;
    for (Row = 0; Row < Height; Row++) {
      SetMem32 ((VOID *)&Pixels[(DestinationY + Row) * Stride + DestinationX], Width * sizeof (UINT32), Color);
    }
    __asm__ volatile ("dsb sy" ::: "memory");
    return EFI_SUCCESS;
  }
  if (Operation != EfiBltBufferToVideo) {
    return mGopBlt (Gop, Buffer, Operation, SourceX, SourceY, DestinationX, DestinationY, Width, Height, Delta);
  }

  // The framebuffer is mapped uncached: a write is cheap, but reading back all
  // of its pixels takes between 0.2 and 6 seconds, depending on the core. GRUB
  // sends the whole screen on each change in graphics mode, so set the opaque
  // byte in cached memory and only ever write to the panel.
  if (Buffer == NULL || Width == 0 || Height == 0 || Width > ARRAY_SIZE (Line) ||
      DestinationX >= Stride || Width > Stride - DestinationX ||
      DestinationY >= Lines || Height > Lines - DestinationY) {
    return EFI_INVALID_PARAMETER;
  }
  if (Delta == 0) {
    Delta = Width * sizeof (UINT32);
  }
  for (Row = 0; Row < Height; Row++) {
    CONST UINT32 *Source = (CONST UINT32 *)((CONST UINT8 *)Buffer + (SourceY + Row) * Delta) + SourceX;
    for (Column = 0; Column < Width; Column++) {
      Line[Column] = Source[Column] | 0xFF000000;
    }
    CopyMem (&Pixels[(DestinationY + Row) * Stride + DestinationX], Line, Width * sizeof (UINT32));
  }
  __asm__ volatile ("dsb sy" ::: "memory");
  return EFI_SUCCESS;
}

STATIC EFI_STATUS EFIAPI
ObserveGrubText (EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *This, CHAR16 *Text)
{
  EFI_STATUS Status = mGraphicsOutput (This, Text);
  UINTN Index;

  if (!EFI_ERROR (Status)) {
    for (; *Text != L'\0'; Text++) {
#if TB375FC_ARCH_BOOT || TB375FC_BUTTONS
      RecordBootText (*Text);
#endif
      for (Index = 0; Index < ARRAY_SIZE (mMarkers); Index++) {
        CONST CHAR16 *Marker = mMarkers[Index];
        if (Marker[mMatched[Index]] != L'\0') {
          mMatched[Index] = *Text == Marker[mMatched[Index]] ? mMatched[Index] + 1 : (*Text == Marker[0]);
        }
      }
    }
  }

  return Status;
}

STATIC EFI_STATUS
PrepareConsole (EFI_SYSTEM_TABLE *System, BOOLEAN Ramoops)
{
  EFI_BOOT_SERVICES *Boot = System->BootServices;
  EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *Output;
  EFI_GRAPHICS_OUTPUT_PROTOCOL *Gop;
  EFI_HANDLE *Handles;
  UINTN Count;
  EFI_HANDLE Display;
  EFI_HANDLE Input = NULL;
  EFI_SIMPLE_TEXT_INPUT_PROTOCOL *TextInput;
  EFI_EVENT Timer;
  EFI_STATUS Status;

  Status = Boot->CreateEvent (EVT_TIMER, TPL_APPLICATION, NULL, NULL, &Timer);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Status = Boot->SetTimer (Timer, TimerRelative, 100000);
  if (!EFI_ERROR (Status)) {
    MicroSecondDelay (30000);
    Status = Boot->CheckEvent (Timer);
  }
  Boot->CloseEvent (Timer);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Status = Boot->LocateHandleBuffer (ByProtocol, &gEfiGraphicsOutputProtocolGuid, NULL, &Count, &Handles);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Display = Handles[0];
  Boot->FreePool (Handles);
  Status = Boot->HandleProtocol (Display, &gEfiGraphicsOutputProtocolGuid, (VOID **)&Gop);
  if (EFI_ERROR (Status)) {
    return Status;
  }
  if (Gop->Mode->FrameBufferBase != TB375FC_FRAMEBUFFER ||
      Gop->Mode->FrameBufferSize < TB375FC_WIDTH * TB375FC_HEIGHT * sizeof (UINT32) ||
      Gop->Mode->Info->PixelFormat != PixelBlueGreenRedReserved8BitPerColor ||
      Gop->Mode->Info->PixelsPerScanLine != TB375FC_WIDTH ||
      Gop->Mode->Info->HorizontalResolution != TB375FC_WIDTH ||
      Gop->Mode->Info->VerticalResolution != TB375FC_HEIGHT) {
    return EFI_UNSUPPORTED;
  }
  mGopBlt = Gop->Blt;
  Gop->Blt = OpaqueFramebufferBlt;
  Status = Boot->ConnectController (Display, NULL, NULL, FALSE);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Status = Boot->HandleProtocol (Display, &gEfiSimpleTextOutProtocolGuid, (VOID **)&Output);
  if (EFI_ERROR (Status)) {
    return Status;
  }

#if TB375FC_BUTTONS
  Status = StartButtons (Boot, Ramoops, &TextInput);
#else
  TextInput = &mEmptyInput;
  Status = Boot->CreateEvent (EVT_NOTIFY_WAIT, TPL_NOTIFY, EmptyInputWait, NULL, &TextInput->WaitForKey);
#endif
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Status = Boot->InstallProtocolInterface (&Input, &gEfiSimpleTextInProtocolGuid, EFI_NATIVE_INTERFACE, TextInput);
  if (EFI_ERROR (Status)) {
    Boot->CloseEvent (TextInput->WaitForKey);
    return Status;
  }

  System->ConsoleInHandle = Input;
  System->ConIn = TextInput;
  System->ConsoleOutHandle = Display;
  System->ConOut = Output;
  System->StandardErrorHandle = Display;
  System->StdErr = Output;
  System->Hdr.CRC32 = 0;
  System->Hdr.CRC32 = CalculateCrc32 (System, System->Hdr.HeaderSize);
  return EFI_SUCCESS;
}

EFI_STATUS
RunEmbeddedGrub (EFI_HANDLE Parent, EFI_SYSTEM_TABLE *System, BOOLEAN Ramoops, GRUB_RESULT *Result)
{
  EFI_BOOT_SERVICES *Boot = System->BootServices;
  EFI_FIRMWARE_VOLUME2_PROTOCOL *Volume;
  EFI_HANDLE *Handles;
  EFI_HANDLE Child;
  EFI_HANDLE Device = NULL;
  VOID *Image = NULL;
  UINTN Count, Index, ImageSize = 0;
  UINT32 Authentication;
  EFI_STATUS Status;

  ZeroMem (Result, sizeof (*Result));
  Status = PrepareConsole (System, Ramoops);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Status = Boot->LocateHandleBuffer (ByProtocol, &gEfiFirmwareVolume2ProtocolGuid, NULL, &Count, &Handles);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Status = EFI_NOT_FOUND;
  for (Index = 0; Index < Count; Index++) {
    if (!EFI_ERROR (Boot->HandleProtocol (Handles[Index], &gEfiFirmwareVolume2ProtocolGuid, (VOID **)&Volume))) {
      Status = Volume->ReadSection (Volume, &mGrubFile, EFI_SECTION_RAW, 0, &Image, &ImageSize, &Authentication);
      if (!EFI_ERROR (Status)) {
        break;
      }
    }
  }
  Boot->FreePool (Handles);
  if (EFI_ERROR (Status)) {
    return Status;
  }
#if TB375FC_REBOOT_DISPATCH
  {
    CHAR8 Entry[NEXT_ENTRY_SIZE];

    if (TakeNextEntry (Entry)) {
      Report (SelectNext (Image, ImageSize, Entry) ? "TB375FC: NEXT ENTRY TAKEN: " :
              "TB375FC: GRUB next selector missing: ", Ramoops);
      Report (Entry, Ramoops);
      Report ("\r\n", Ramoops);
    }
  }
  if (AndroidRecoveryRequested ()) {
    Report (SelectRecovery (Image, ImageSize) ? "TB375FC: Android requested recovery or fastbootd\r\n" :
            "TB375FC: GRUB recovery selector missing or ambiguous\r\n", Ramoops);
  }
#endif

  Status = Boot->InstallProtocolInterface (
                   &Device, &gEfiDevicePathProtocolGuid, EFI_NATIVE_INTERFACE, &mGrubDevice
                   );
  if (!EFI_ERROR (Status)) {
    Status = Boot->LoadImage (FALSE, Parent, &mGrubPath.Device.Header, Image, ImageSize, &Child);
  }
  Boot->FreePool (Image);
  if (!EFI_ERROR (Status)) {
    ZeroMem (mMatched, sizeof (mMatched));
#if TB375FC_ARCH_BOOT || TB375FC_BUTTONS
    mRamoops = Ramoops;
    mBootLineLength = 0;
#endif
    mGraphicsOutput = System->ConOut->OutputString;
    System->ConOut->OutputString = ObserveGrubText;
    Status = Boot->StartImage (Child, NULL, NULL);
    System->ConOut->OutputString = mGraphicsOutput;
    Result->MenuPainted = mMarkers[0][mMatched[0]] == L'\0';
    Result->ArchRead = mMarkers[1][mMatched[1]] == L'\0';
    Result->KernelLoaded = mMarkers[2][mMatched[2]] == L'\0';
    Result->InitrdRead = mMarkers[3][mMatched[3]] == L'\0';
  }

  if (Device != NULL) {
    Boot->UninstallProtocolInterface (Device, &gEfiDevicePathProtocolGuid, &mGrubDevice);
  }
  return Status;
}
#endif
