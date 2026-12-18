[Defines]
  PLATFORM_NAME                  = a04s
  PLATFORM_GUID                  = 559146a7-b4f7-4ed1-9a7f-4f9f8f4081a2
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
  GCC:*_*_AARCH64_CC_FLAGS = -DENABLE_SIMPLE_INIT

[PcdsFixedAtBuild.common]
  gSamsungTokenSpaceGuid.PcdMipiFrameBufferWidth|720      
  gSamsungTokenSpaceGuid.PcdMipiFrameBufferHeight|1600

  # Simple Init
  gSimpleInitTokenSpaceGuid.PcdGuiDefaultDPI|320

  gRenegadePkgTokenSpaceGuid.PcdDeviceVendor|"Samsung"
  gRenegadePkgTokenSpaceGuid.PcdDeviceProduct|"Galaxy A04s"
  gRenegadePkgTokenSpaceGuid.PcdDeviceCodeName|"exynos850"
