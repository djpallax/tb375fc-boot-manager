// SPDX-License-Identifier: BSD-2-Clause-Patent
#include <Uefi.h>
#include <Guid/Fdt.h>
#include <Guid/LinuxEfiInitrdMedia.h>
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/CacheMaintenanceLib.h>
#include <Library/FdtLib.h>
#include <Library/UefiLib.h>
#include <Protocol/DevicePath.h>
#include <Protocol/LoadFile2.h>

#define PAYLOAD_BASE 0x52000000ULL
#define PAYLOAD_LIMIT (96 * SIZE_1MB)
#define KERNEL_TAIL_LIMIT (8 * SIZE_1MB)
#define IMAGE_MAGIC 0x644D5241U
#define BUNDLE_MAGIC SIGNATURE_64 ('T', 'B', '3', '7', 'L', 'N', 'X', '1')

typedef struct {
  UINT64 Magic;
  UINT32 ImageLength;
  UINT32 InitrdLength;
} BUNDLE_HEADER;

typedef struct {
  UINT32 Code[2];
  UINT64 TextOffset;
  UINT64 ImageSize;
  UINT64 Flags;
  UINT64 Reserved[3];
  UINT32 Magic;
  UINT32 PeOffset;
} ARM64_IMAGE_HEADER;

STATIC struct {
  VENDOR_DEVICE_PATH Vendor;
  EFI_DEVICE_PATH_PROTOCOL End;
} mInitrdPath = {
  { { MEDIA_DEVICE_PATH, MEDIA_VENDOR_DP, { sizeof (VENDOR_DEVICE_PATH), 0 } },
    LINUX_EFI_INITRD_MEDIA_GUID },
  { END_DEVICE_PATH_TYPE, END_ENTIRE_DEVICE_PATH_SUBTYPE, { sizeof (EFI_DEVICE_PATH_PROTOCOL), 0 } }
};

VOID EFIAPI EnterNativeLinux (UINTN Kernel, UINTN Fdt) NORETURN;

STATIC INT32
PrepareFdt (VOID *Fdt, UINTN Start, UINTN End)
{
  STATIC CONST CHAR8 *CONST EfiProps[] = {
    "linux,uefi-system-table", "linux,uefi-mmap-start", "linux,uefi-mmap-size",
    "linux,uefi-mmap-desc-size", "linux,uefi-mmap-desc-ver"
  };
  STATIC CONST CHAR8 Marker[] = " tb375fc.lineage_trial=native-memory";
  CHAR8 BootArgs[2048];
  INT32 Chosen, Length, Result;
  UINTN Index;
  CONST CHAR8 *Args;

  Chosen = FdtPathOffset (Fdt, "/chosen");
  if (Chosen < 0) {
    return Chosen;
  }
  Args = FdtGetProp (Fdt, Chosen, "bootargs", &Length);
  if (Args == NULL || Length <= 0 || Length > sizeof (BootArgs) - sizeof (Marker) + 1 ||
      AsciiStrnLenS (Args, (UINTN)Length) != (UINTN)Length - 1) {
    return -FDT_ERR_BADVALUE;
  }
  CopyMem (BootArgs, Args, Length - 1);
  CopyMem (BootArgs + Length - 1, Marker, sizeof (Marker));
  for (Index = 0; Index < ARRAY_SIZE (EfiProps); Index++) {
    Result = FdtDelProp (Fdt, Chosen, EfiProps[Index]);
    if (Result != 0 && Result != -FDT_ERR_NOTFOUND) {
      return Result;
    }
  }
  if (FdtSetPropString (Fdt, Chosen, "bootargs", BootArgs) != 0 ||
      FdtSetPropU64 (Fdt, Chosen, "linux,initrd-start", Start) != 0 ||
      FdtSetPropU64 (Fdt, Chosen, "linux,initrd-end", End) != 0) {
    return -FDT_ERR_NOSPACE;
  }
  return FdtPack (Fdt);
}

EFI_STATUS EFIAPI
NativeLineage (EFI_HANDLE ImageHandle, EFI_SYSTEM_TABLE *System)
{
  EFI_BOOT_SERVICES *Boot = System->BootServices;
  EFI_DEVICE_PATH_PROTOCOL *Path = &mInitrdPath.Vendor.Header;
  EFI_LOAD_FILE2_PROTOCOL *Load;
  EFI_HANDLE Handle;
  EFI_STATUS Status;
  VOID *OriginalFdt, *Fdt = NULL;
  EFI_PHYSICAL_ADDRESS Payload = PAYLOAD_BASE;
  BUNDLE_HEADER *Bundle;
  ARM64_IMAGE_HEADER *Header;
  UINTN FdtSize, Size = 0, PayloadPages, KernelSize, ImageLength, InitrdSize, Initrd;
  UINTN MapSize = 0, MapCapacity, MapKey, DescriptorSize;
  EFI_MEMORY_DESCRIPTOR *Map = NULL;
  UINT32 Version;

  Status = EfiGetSystemConfigurationTable (&gFdtTableGuid, &OriginalFdt);
  if (EFI_ERROR (Status) || OriginalFdt == NULL || FdtCheckHeader (OriginalFdt) != 0 ||
      FdtTotalSize (OriginalFdt) > 2 * SIZE_1MB) {
    return EFI_COMPROMISED_DATA;
  }
  Status = Boot->LocateDevicePath (&gEfiLoadFile2ProtocolGuid, &Path, &Handle);
  if (!EFI_ERROR (Status)) {
    Status = Boot->HandleProtocol (Handle, &gEfiLoadFile2ProtocolGuid, (VOID **)&Load);
  }
  if (EFI_ERROR (Status)) {
    return Status;
  }
  Status = Load->LoadFile (Load, Path, FALSE, &Size, NULL);
  if (Status != EFI_BUFFER_TOO_SMALL || Size < sizeof (*Bundle) + sizeof (*Header) ||
      Size > PAYLOAD_LIMIT - KERNEL_TAIL_LIMIT) {
    return EFI_BAD_BUFFER_SIZE;
  }
  // Linux may clear BSS through ImageSize, beyond the end of the input file.
  PayloadPages = EFI_SIZE_TO_PAGES (Size + KERNEL_TAIL_LIMIT);
  Status = Boot->AllocatePages (AllocateAddress, EfiLoaderData, PayloadPages, &Payload);
  if (EFI_ERROR (Status)) {
    return Status;
  }
  Bundle = (VOID *)(UINTN)Payload;
  Status = Load->LoadFile (Load, Path, FALSE, &Size, Bundle);
  if (EFI_ERROR (Status)) {
    goto Cleanup;
  }
  Status = EFI_COMPROMISED_DATA;
  if (Size < sizeof (*Bundle) + sizeof (*Header) || Bundle->Magic != BUNDLE_MAGIC ||
      Bundle->ImageLength < sizeof (*Header) || Bundle->ImageLength % 4 != 0 ||
      Bundle->ImageLength > Size - sizeof (*Bundle) || Bundle->InitrdLength < 4 ||
      Bundle->InitrdLength != Size - sizeof (*Bundle) - Bundle->ImageLength) {
    goto Cleanup;
  }
  Header = (VOID *)(Bundle + 1);
  if (Header->Magic != IMAGE_MAGIC || Header->TextOffset != 0 ||
      (Header->Flags & 1) != 0 || Header->ImageSize < Bundle->ImageLength ||
      Header->ImageSize - Bundle->ImageLength > KERNEL_TAIL_LIMIT - SIZE_4KB) {
    goto Cleanup;
  }
  ImageLength = Bundle->ImageLength;
  InitrdSize = Bundle->InitrdLength;
  KernelSize = ALIGN_VALUE ((UINTN)Header->ImageSize, SIZE_4KB);
  Initrd = (UINTN)Payload + KernelSize;
  CopyMem ((VOID *)Initrd, (CONST UINT8 *)Header + ImageLength, InitrdSize);
  CopyMem (Bundle, Header, ImageLength);
  ZeroMem ((UINT8 *)Bundle + ImageLength, KernelSize - ImageLength);

  FdtSize = FdtTotalSize (OriginalFdt) + SIZE_4KB;
  Status = Boot->AllocatePool (EfiLoaderData, FdtSize, &Fdt);
  if (EFI_ERROR (Status)) {
    goto Cleanup;
  }
  if (FdtOpenInto (OriginalFdt, Fdt, (INT32)FdtSize) != 0 ||
      PrepareFdt (Fdt, Initrd, Initrd + InitrdSize) != 0) {
    Status = EFI_COMPROMISED_DATA;
    goto Cleanup;
  }

  WriteBackDataCacheRange (Bundle, KernelSize + InitrdSize);
  WriteBackDataCacheRange (Fdt, FdtTotalSize (Fdt));
  Status = Boot->GetMemoryMap (&MapSize, NULL, &MapKey, &DescriptorSize, &Version);
  if (Status != EFI_BUFFER_TOO_SMALL || DescriptorSize < sizeof (*Map)) {
    Status = EFI_DEVICE_ERROR;
    goto Cleanup;
  }
  MapCapacity = MapSize + 8 * DescriptorSize;
  Status = Boot->AllocatePool (EfiLoaderData, MapCapacity, (VOID **)&Map);
  if (EFI_ERROR (Status)) {
    goto Cleanup;
  }
  MapSize = MapCapacity;
  Status = Boot->GetMemoryMap (&MapSize, Map, &MapKey, &DescriptorSize, &Version);
  if (!EFI_ERROR (Status)) {
    Status = Boot->ExitBootServices (ImageHandle, MapKey);
    if (Status == EFI_INVALID_PARAMETER) {
      // After the first exit attempt, use only the current map and exit again.
      MapSize = MapCapacity;
      Status = Boot->GetMemoryMap (&MapSize, Map, &MapKey, &DescriptorSize, &Version);
      if (!EFI_ERROR (Status)) {
        Status = Boot->ExitBootServices (ImageHandle, MapKey);
      }
    }
    if (EFI_ERROR (Status)) {
      System->RuntimeServices->ResetSystem (EfiResetCold, Status, 0, NULL);
      CpuDeadLoop ();
    }
    EnterNativeLinux ((UINTN)Payload, (UINTN)Fdt);
  }

Cleanup:
  if (Map != NULL) {
    Boot->FreePool (Map);
  }
  if (Fdt != NULL) {
    Boot->FreePool (Fdt);
  }
  Boot->FreePages (Payload, PayloadPages);
  return Status;
}
