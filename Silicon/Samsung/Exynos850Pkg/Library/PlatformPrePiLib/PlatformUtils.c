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
  // FrameBufferSerialPortLib keeps its own cursor position; the old
  // shared-cursor slot at FB base + frame size is outside the A127F
  // framebuffer mapping (0xFA465000) and faults on real hardware.
}

VOID UartInit(VOID)
{
  SerialPortInitialize();

  DEBUG((EFI_D_INFO, "\nRenegade Project edk2-exynos (AArch64)\n"));
  DEBUG(
      (EFI_D_INFO, "Firmware version %s built %a %a\n\n",
       (CHAR16 *)PcdGetPtr(PcdFirmwareVersionString), __TIME__, __DATE__));
}

#ifdef ENABLE_EARLY_REBOOT_MARKER
STATIC
UINT64
ReadCntVct (
  VOID
  )
{
  UINT64 Value;
  __asm__ volatile ("mrs %0, cntvct_el0" : "=r" (Value));
  return Value;
}
#endif

VOID PlatformInitialize()
{
  // S-Boot on Exynos 850 does not program CNTFRQ_EL0 (the stock DTB carries
  // clock-frequency = <26000000> for Linux). UEFI's timer driver reads it,
  // so set it here before DXE starts.
  ArmWriteCntFrq(FixedPcdGet32(PcdArmArchTimerFreqInHz));

#ifdef ENABLE_EARLY_REBOOT_MARKER
  //
  // Liveness test: if CEntryPoint / PrePi is reached, wait ~5 s and then
  // pulse the PMU software reset so the phone visibly reboots in a loop.
  // If the splash never restarts, execution died before PrePi (BootShim).
  //
  {
    UINT64 Start = ReadCntVct ();
    UINT64 Ticks = 5ULL * FixedPcdGet32(PcdArmArchTimerFreqInHz);
    UINTN  Guard = 0;

    while (((ReadCntVct () - Start) < Ticks) && (Guard < 0x80000000U)) {
      __asm__ volatile ("yield");
      Guard++;
    }

    MmioWrite32 (0x11863A00UL, 2U); // PMU_SYSTEM_CONFIGURATION = SWRESET
    ArmDataSynchronizationBarrier ();
    for (;;) {
      __asm__ volatile ("wfi");
    }
  }
#endif

  /**/
  //enable fb (DECON_F on Exynos 850)
  MmioWrite32(0x13060070,0x1281);
    /* Clear screen at new FB address (720x1600x4 = 0x465000) */
  UINT8 *base = (UINT8 *)0xFA000000ull;
  for (UINTN i = 0; i < 0x00465000; i++) {
    base[i] = 0;
  }
  UartInit();

  // Early liveness marker: a bright green bar at the top of the framebuffer.
  // If it shows up after the bootloader warning, BootShim + PrePi ran.
  {
    UINT8 *Bar = (UINT8 *)0xFA000000ull;
    for (UINTN i = 0; i < 8 * FixedPcdGet32(PcdMipiFrameBufferWidth) * 4; i += 4) {
      Bar[i + 0] = 0x00; // B
      Bar[i + 1] = 0xFF; // G
      Bar[i + 2] = 0x00; // R
      Bar[i + 3] = 0xFF; // A
    }
  }
}
