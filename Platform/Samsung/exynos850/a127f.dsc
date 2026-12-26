[Defines]
  PLATFORM_NAME                  = a127f
  PLATFORM_GUID                  = 3f6b3f0e-6f7d-4f3e-9c1d-a127fa12a127
  PLATFORM_VERSION               = 0.1
  DSC_SPECIFICATION              = 0x00010019
  OUTPUT_DIRECTORY               = Build/$(PLATFORM_NAME)
  SUPPORTED_ARCHITECTURES        = AARCH64
  BUILD_TARGETS                  = DEBUG|RELEASE
  SKUID_IDENTIFIER               = DEFAULT
  FLASH_DEFINITION               = Platform/Samsung/exynos850/exynos850.fdf
  DEVICE_DXE_FV_COMPONENTS       = Platform/Samsung/exynos850/exynos850.fdf.inc

!include Platform/Samsung/exynos850/exynos850.dsc

[BuildOptions.common]
  GCC:*_*_AARCH64_CC_FLAGS     = -DENABLE_SIMPLE_INIT -DENABLE_WATCH_REBOOT_MODE=1 -DENABLE_EARLY_REBOOT_MARKER=1

[PcdsFixedAtBuild.common]
  gSamsungTokenSpaceGuid.PcdMipiFrameBufferWidth|720
  gSamsungTokenSpaceGuid.PcdMipiFrameBufferHeight|1600
  gSamsungTokenSpaceGuid.PcdMipiFrameBufferVisibleWidth|720
  gSamsungTokenSpaceGuid.PcdMipiFrameBufferVisibleHeight|1600

  # Simple Init
  gSimpleInitTokenSpaceGuid.PcdGuiDefaultDPI|300

  gRenegadePkgTokenSpaceGuid.PcdDeviceVendor|"Samsung"
  gRenegadePkgTokenSpaceGuid.PcdDeviceProduct|"Galaxy A12"
  gRenegadePkgTokenSpaceGuid.PcdDeviceCodeName|"a12s"
