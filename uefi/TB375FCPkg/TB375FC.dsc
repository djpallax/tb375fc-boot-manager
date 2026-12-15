# SPDX-License-Identifier: BSD-2-Clause-Patent
[Defines]
  PLATFORM_NAME = TB375FC
  PLATFORM_GUID = c9981ea1-4b0f-48f9-8b12-019c5d2cea83
  PLATFORM_VERSION = 0.1
  DSC_SPECIFICATION = 0x00010005
  OUTPUT_DIRECTORY = Build/TB375FC
  SUPPORTED_ARCHITECTURES = AARCH64
  BUILD_TARGETS = DEBUG
  SKUID_IDENTIFIER = DEFAULT
  FLASH_DEFINITION = TB375FCPkg/TB375FC.fdf
  USE_CUSTOM_DISPLAY_DRIVER = 1
  USE_PHYSICAL_TIMER = 1

!include SiliciumPkg/SiliciumPkg.dsc.inc

[BuildOptions]
  *_*_AARCH64_CC_FLAGS = -march=armv8-a -mstrict-align -DTB375FC_QEMU=$(TB375FC_QEMU) -DTB375FC_UFS_SNAPSHOT=$(TB375FC_UFS_SNAPSHOT) -DTB375FC_UFS_READ=$(TB375FC_UFS_READ) -DTB375FC_UFS_BLOCK=$(TB375FC_UFS_BLOCK) -DTB375FC_UART_LOOPBACK=$(TB375FC_UART_LOOPBACK) -DTB375FC_GRUB=$(TB375FC_GRUB) -DTB375FC_KERNEL_LOAD=$(TB375FC_KERNEL_LOAD) -DTB375FC_ARCH_BOOT=$(TB375FC_ARCH_BOOT) -DTB375FC_BUTTONS=$(TB375FC_BUTTONS) -DTB375FC_DIRECT=$(TB375FC_DIRECT) -DTB375FC_REBOOT_DISPATCH=$(TB375FC_REBOOT_DISPATCH)

[PcdsFixedAtBuild]
  gArmTokenSpaceGuid.PcdSystemMemoryBase|0x40000000
!if $(TB375FC_QEMU) == 1
  gArmTokenSpaceGuid.PcdGicDistributorBase|0x08000000
  gArmTokenSpaceGuid.PcdGicRedistributorsBase|0x080a0000
!else
  gArmTokenSpaceGuid.PcdGicDistributorBase|0x0c400000
  gArmTokenSpaceGuid.PcdGicRedistributorsBase|0x0c440000
!endif
  gArmPlatformTokenSpaceGuid.PcdCPUCoresStackBase|0x40400000
  gArmPlatformTokenSpaceGuid.PcdCPUCorePrimaryStackSize|0x40000
  gArmPlatformTokenSpaceGuid.PcdCoreCount|1
  gArmPlatformTokenSpaceGuid.PcdClusterCount|1
  gSiliciumPkgTokenSpaceGuid.PcdSmbiosSystemManufacturer|L"Lenovo"
  gSiliciumPkgTokenSpaceGuid.PcdSmbiosSystemModel|L"TB375FC DXE probe"
!if $(TB375FC_GRUB) == 1
  gSiliciumPkgTokenSpaceGuid.PcdFrameBufferWidth|2944
  gSiliciumPkgTokenSpaceGuid.PcdFrameBufferHeight|1840
  gSiliciumPkgTokenSpaceGuid.PcdFrameBufferColorDepth|32
  gSiliciumPkgTokenSpaceGuid.PcdFrameBufferPixelsPerScanLine|2944
!endif
!if $(TB375FC_QEMU) == 1
  gArmTokenSpaceGuid.PcdMonitorConduitHvc|TRUE
!endif

[LibraryClasses]
  MemoryMapLib|TB375FCPkg/MemoryMap.inf
  SerialPortLib|TB375FCPkg/Serial.inf

[Components]
  TB375FCPkg/Checkpoint.inf
  TB375FCPkg/NativeLineage.inf
!if $(TB375FC_UFS_BLOCK) == 1
  MdeModulePkg/Universal/Disk/DiskIoDxe/DiskIoDxe.inf
  MdeModulePkg/Universal/Disk/PartitionDxe/PartitionDxe.inf
!endif
!if $(TB375FC_GRUB) == 1
  SiliciumPkg/Drivers/SimpleFbDxe/SimpleFbDxe.inf
!endif
