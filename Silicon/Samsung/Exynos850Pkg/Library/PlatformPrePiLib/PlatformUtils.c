#include <Library/PcdLib.h>
#include <Library/ArmLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/DebugLib.h>
#include <Library/IoLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/HobLib.h>
#include <Library/SerialPortLib.h>
#include <Library/PrintLib.h>
#include <Library/BaseLib.h>
#include <Library/MemoryMapHelperLib.h>
#include <Library/PlatformPrePiLib.h>

#include "PlatformUtils.h"


VOID InitializeSharedUartBuffers(VOID)
{
  INTN* pFbConPosition = (INTN*)(FixedPcdGet32(PcdMipiFrameBufferAddress) + (FixedPcdGet32(PcdMipiFrameBufferWidth) * 
                                                                              FixedPcdGet32(PcdMipiFrameBufferHeight) * 
                                                                              FixedPcdGet32(PcdMipiFrameBufferPixelBpp) / 8));

  *(pFbConPosition + 0) = 0;
  *(pFbConPosition + 1) = 0;
}

VOID UartInit(VOID)
{
  SerialPortInitialize();

  InitializeSharedUartBuffers();

  DEBUG((EFI_D_INFO, "\nRenegade Project edk2-exynos (AArch64)\n"));
  DEBUG(
      (EFI_D_INFO, "Firmware version %s built %a %a\n\n",
       (CHAR16 *)PcdGetPtr(PcdFirmwareVersionString), __TIME__, __DATE__));
}

VOID PlatformInitialize()
{
  // S-Boot on Exynos 850 does not program CNTFRQ_EL0 (the stock DTB carries
  // clock-frequency = <26000000> for Linux). UEFI's timer driver reads it,
  // so set it here before DXE starts.
  ArmWriteCntFrq(FixedPcdGet32(PcdArmArchTimerFreqInHz));

  /**/
  //enable fb (DECON_F on Exynos 850)
  MmioWrite32(0x13060070,0x1281);
    /* Clear screen at new FB address (720x1600x4 = 0x465000) */
  UINT8 *base = (UINT8 *)0xFA000000ull;
  for (UINTN i = 0; i < 0x00465000; i++) {
    base[i] = 0;
  }
  UartInit();
}
