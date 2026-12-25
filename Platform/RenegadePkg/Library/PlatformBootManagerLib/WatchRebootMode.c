/** @file
  Galaxy Watch-style Reboot Mode menu for Galaxy A12 (SM-A127F).

  Draws a black screen with the orange "REBOOT MODE" title and four entries
  (Continue to normal boot / Recovery Boot / Download Mode / Power Off),
  navigated with the volume keys: a short press moves the blue selection,
  a long press (or both volume keys together) confirms it.

  Recovery and Download use the Samsung PMU reset reason register
  (INFORM3) followed by a PMU software reset, which S-Boot consumes on the
  next boot to set REBOOT_MODE. Power Off clears PS_HOLD.

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#include <Uefi.h>
#include <Library/ArmLib.h>
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/DebugLib.h>
#include <Library/IoLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/TimerLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/UefiRuntimeServicesTableLib.h>
#include <Library/UefiLib.h>
#include <Protocol/GraphicsOutput.h>

#include "WatchRebootMode.h"
#include "WatchRebootModeFont.h"

//
// Exynos 850 PMU (system-controller@11860000).
//
#define PMU_BASE                  0x11860000UL
#define PMU_INFORM3               (PMU_BASE + 0x080CUL)
#define PMU_SYSTEM_CONFIGURATION  (PMU_BASE + 0x3A00UL)
#define PMU_PS_HOLD_CONTROL       (PMU_BASE + 0x030CUL)
#define PMU_SWRESET               (1UL << 1)
#define PMU_PS_HOLD_BIT           (1UL << 8)

//
// Samsung PINFORM reset reasons (sec_reboot.c).
//
#define RESET_REASON_DOWNLOAD     0x12345601UL
#define RESET_REASON_RECOVERY     0x12345604UL

//
// Galaxy A12 volume keys on GPIO_ALIVE (pinctrl@11850000), active low:
//   vol down = gpa1-0 (bank +0x20, data +0x04, bit 0)
//   vol up   = gpa0-7 (bank +0x00, data +0x04, bit 7)
//
#define VOL_DOWN_REG              (0x11850000UL + 0x20UL + 0x04UL)
#define VOL_DOWN_BIT              0U
#define VOL_UP_REG                (0x11850000UL + 0x00UL + 0x04UL)
#define VOL_UP_BIT                7U

#define REBOOT_MODE_ITEM_COUNT    4U
#define REBOOT_MODE_TIMEOUT_MS    8000U
#define REBOOT_MODE_LONG_PRESS_MS 700U
#define REBOOT_MODE_DEBOUNCE_MS   25U
#define REBOOT_MODE_POLL_US       10000U

STATIC CONST CHAR8 *mMenuItems[REBOOT_MODE_ITEM_COUNT] = {
  "1. Continue to normal boot",
  "2. Recovery Boot",
  "3. Download Mode",
  "4. Power Off"
};

STATIC EFI_GRAPHICS_OUTPUT_PROTOCOL  *mGop;
STATIC EFI_GRAPHICS_OUTPUT_BLT_PIXEL *mBackBuffer;
STATIC UINTN                          mWidth;
STATIC UINTN                          mHeight;

typedef struct {
  BOOLEAN    RawDown;
  UINT64     RawSinceMs;
  BOOLEAN    StableDown;
  UINT64     PressStartMs;
  BOOLEAN    LongFired;
  BOOLEAN    Released;
} WATCH_KEY_STATE;

STATIC
EFI_GRAPHICS_OUTPUT_BLT_PIXEL
MakePixel (
  IN UINT8  Red,
  IN UINT8  Green,
  IN UINT8  Blue
  )
{
  EFI_GRAPHICS_OUTPUT_BLT_PIXEL  Pixel;

  Pixel.Blue     = Blue;
  Pixel.Green    = Green;
  Pixel.Red      = Red;
  Pixel.Reserved = 0;
  return Pixel;
}

STATIC
UINTN
WatchTextWidth (
  IN CONST CHAR8  *Text,
  IN UINTN         Scale
  )
{
  UINTN  Length;

  Length = AsciiStrLen (Text);
  if (Length == 0U) {
    return 0U;
  }

  return Length * 6U * Scale - Scale;
}

STATIC
VOID
WatchDrawText (
  IN UINTN                            X,
  IN UINTN                            Y,
  IN CONST CHAR8                     *Text,
  IN UINTN                            Scale,
  IN EFI_GRAPHICS_OUTPUT_BLT_PIXEL    Color
  )
{
  UINTN        Row;
  UINTN        Col;
  UINTN        Dx;
  UINTN        Dy;
  UINTN        Px;
  UINTN        Py;
  UINT8        Ch;
  UINT8        Bits;
  CONST UINT8  *Glyph;

  for ( ; *Text != '\0'; Text++, X += 6U * Scale) {
    Ch = (UINT8)*Text;
    if ((Ch < WATCH_FONT_FIRST_CHAR) || (Ch > WATCH_FONT_LAST_CHAR)) {
      Ch = (UINT8)'?';
    }

    Glyph = mWatchFont5x7[Ch - WATCH_FONT_FIRST_CHAR];
    for (Row = 0U; Row < 7U; Row++) {
      Bits = Glyph[Row];
      for (Col = 0U; Col < 5U; Col++) {
        if ((Bits & (1U << (4U - Col))) == 0U) {
          continue;
        }

        for (Dy = 0U; Dy < Scale; Dy++) {
          Py = Y + Row * Scale + Dy;
          if (Py >= mHeight) {
            continue;
          }

          for (Dx = 0U; Dx < Scale; Dx++) {
            Px = X + Col * Scale + Dx;
            if (Px < mWidth) {
              mBackBuffer[Py * mWidth + Px] = Color;
            }
          }
        }
      }
    }
  }
}

STATIC
VOID
WatchDrawTextCentered (
  IN UINTN                          Y,
  IN CONST CHAR8                   *Text,
  IN UINTN                          Scale,
  IN EFI_GRAPHICS_OUTPUT_BLT_PIXEL  Color
  )
{
  UINTN  TextWidth;
  UINTN  X;

  TextWidth = WatchTextWidth (Text, Scale);
  X         = (TextWidth < mWidth) ? ((mWidth - TextWidth) / 2U) : 0U;
  WatchDrawText (X, Y, Text, Scale, Color);
}

STATIC
VOID
WatchFillScreen (
  IN EFI_GRAPHICS_OUTPUT_BLT_PIXEL  Color
  )
{
  UINTN  Index;
  UINTN  Count;

  Count = mWidth * mHeight;
  for (Index = 0U; Index < Count; Index++) {
    mBackBuffer[Index] = Color;
  }
}

STATIC
VOID
WatchPresent (
  VOID
  )
{
  EFI_STATUS  Status;

  if ((mGop == NULL) || (mBackBuffer == NULL)) {
    return;
  }

  Status = mGop->Blt (
                   mGop,
                   mBackBuffer,
                   EfiBltBufferToVideo,
                   0,
                   0,
                   0,
                   0,
                   mWidth,
                   mHeight,
                   0
                   );
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_WARN, "WatchRebootMode: Blt failed: %r\n", Status));
  }
}

STATIC
VOID
WatchDrawMenu (
  IN UINTN    Selection,
  IN UINTN    SecondsLeft,
  IN BOOLEAN  ShowCountdown
  )
{
  EFI_GRAPHICS_OUTPUT_BLT_PIXEL  Background;
  EFI_GRAPHICS_OUTPUT_BLT_PIXEL  TitleColor;
  EFI_GRAPHICS_OUTPUT_BLT_PIXEL  TextColor;
  EFI_GRAPHICS_OUTPUT_BLT_PIXEL  SelectedColor;
  EFI_GRAPHICS_OUTPUT_BLT_PIXEL  HintColor;
  EFI_GRAPHICS_OUTPUT_BLT_PIXEL  CountdownColor;
  UINTN                          ItemScale;
  UINTN                          TitleScale;
  UINTN                          HintScale;
  UINTN                          CountdownScale;
  UINTN                          TitleY;
  UINTN                          ItemY;
  UINTN                          LineHeight;
  UINTN                          HintsY;
  UINTN                          HintStep;
  UINTN                          CountdownY;
  UINTN                          Index;
  CHAR8                          Countdown[] = "Auto-continue in 0 s";

  Background     = MakePixel (0, 0, 0);
  TitleColor     = MakePixel (255, 166, 32);
  TextColor      = MakePixel (245, 245, 245);
  SelectedColor  = MakePixel (70, 170, 255);
  HintColor      = MakePixel (135, 135, 135);
  CountdownColor = MakePixel (95, 95, 95);

  //
  // Scale the layout to the 720x1600 A127F panel (26 characters wide for
  // the longest menu entry gives four-times scaled 5x7 glyphs).
  //
  ItemScale = (mWidth - 16U) / (6U * 26U - 1U);
  if (ItemScale < 2U) {
    ItemScale = 2U;
  }

  TitleScale     = ItemScale + 1U;
  HintScale      = (ItemScale > 2U) ? (ItemScale - 1U) : ItemScale;
  CountdownScale = (HintScale > 1U) ? (HintScale - 1U) : HintScale;

  TitleY     = (mHeight * 500U) / 1600U;
  ItemY      = TitleY + 7U * TitleScale + (mHeight * 80U) / 1600U;
  LineHeight = (mHeight * 72U) / 1600U;
  HintsY     = (mHeight * 1310U) / 1600U;
  HintStep   = (mHeight * 44U) / 1600U;
  CountdownY = (mHeight * 1440U) / 1600U;

  WatchFillScreen (Background);
  WatchDrawTextCentered (TitleY, "REBOOT MODE", TitleScale, TitleColor);

  for (Index = 0U; Index < REBOOT_MODE_ITEM_COUNT; Index++) {
    WatchDrawTextCentered (
      ItemY + Index * LineHeight,
      mMenuItems[Index],
      ItemScale,
      (Index == Selection) ? SelectedColor : TextColor
      );
  }

  WatchDrawTextCentered (HintsY, "Vol Up / Vol Down: move", HintScale, HintColor);
  WatchDrawTextCentered (
    HintsY + HintStep,
    "Hold or both keys: select",
    HintScale,
    HintColor
    );

  if (ShowCountdown && (SecondsLeft <= 9U)) {
    Countdown[17] = (CHAR8)('0' + SecondsLeft);
    WatchDrawTextCentered (CountdownY, Countdown, CountdownScale, CountdownColor);
  }

  WatchPresent ();
}

STATIC
VOID
WatchDrawStatus (
  IN CONST CHAR8  *Text
  )
{
  UINTN  Scale;
  UINTN  TextY;

  Scale = (mWidth >= 640U) ? 6U : 4U;
  TextY = (mHeight > 7U * Scale) ? ((mHeight - 7U * Scale) / 2U) : 0U;

  WatchFillScreen (MakePixel (0, 0, 0));
  WatchDrawTextCentered (TextY, Text, Scale, MakePixel (245, 245, 245));
  WatchPresent ();
}

STATIC
VOID
WatchRebootWithReason (
  IN UINT32  Reason
  )
{
  WatchDrawStatus ("Rebooting...");
  gBS->Stall (700U * 1000U);

  MmioWrite32 ((UINTN)PMU_INFORM3, Reason);
  ArmDataSynchronizationBarrier ();
  MmioWrite32 ((UINTN)PMU_SYSTEM_CONFIGURATION, (UINT32)PMU_SWRESET);
  ArmDataSynchronizationBarrier ();

  //
  // The PMU software reset is instant. If it somehow did not fire, fall back
  // to a PSCI cold reset; INFORM3 survives the reset.
  //
  gBS->Stall (2000U * 1000U);
  gRT->ResetSystem (EfiResetCold, EFI_SUCCESS, 0, NULL);
  CpuDeadLoop ();
}

STATIC
VOID
WatchPowerOff (
  VOID
  )
{
  UINT32  Value;

  WatchDrawStatus ("Powering off...");
  gBS->Stall (700U * 1000U);

  Value = MmioRead32 ((UINTN)PMU_PS_HOLD_CONTROL);
  MmioWrite32 (
    (UINTN)PMU_PS_HOLD_CONTROL,
    Value & ~(UINT32)PMU_PS_HOLD_BIT
    );
  ArmDataSynchronizationBarrier ();

  gBS->Stall (1500U * 1000U);
  gRT->ResetSystem (EfiResetShutdown, EFI_SUCCESS, 0, NULL);
  CpuDeadLoop ();
}

STATIC
BOOLEAN
WatchIsKeyDown (
  IN UINTN   Reg,
  IN UINT32  Bit
  )
{
  return ((MmioRead32 ((UINTN)Reg) & (1U << Bit)) == 0U);
}

STATIC
UINT64
WatchNowMs (
  VOID
  )
{
  return GetTimeInNanoSecond (GetPerformanceCounter ()) / 1000000ULL;
}

STATIC
VOID
WatchUpdateKey (
  IN OUT WATCH_KEY_STATE  *Key,
  IN     BOOLEAN          RawDown,
  IN     UINT64           NowMs
  )
{
  if (RawDown != Key->RawDown) {
    Key->RawDown    = RawDown;
    Key->RawSinceMs = NowMs;
  }

  if ((Key->StableDown != Key->RawDown) &&
      ((NowMs - Key->RawSinceMs) >= REBOOT_MODE_DEBOUNCE_MS))
  {
    Key->StableDown = Key->RawDown;
    if (Key->StableDown) {
      Key->PressStartMs = NowMs;
      Key->LongFired    = FALSE;
      Key->Released     = FALSE;
    } else if (!Key->LongFired) {
      Key->Released = TRUE;
    }
  }
}

VOID
EFIAPI
WatchRebootModeMenu (
  VOID
  )
{
  EFI_STATUS      Status;
  UINTN           Width;
  UINTN           Height;
  WATCH_KEY_STATE VolDownKey;
  WATCH_KEY_STATE VolUpKey;
  UINTN           Selection;
  UINTN           TimeoutMs;
  UINTN           SecondsLeft;
  UINTN           LastDrawnSelection;
  UINTN           LastDrawnSeconds;
  UINT64          NowMs;
  UINT64          LastTickMs;
  UINT64          ReleaseWaitStartMs;
  UINT64          DeltaMs;
  BOOLEAN         Dirty;
  BOOLEAN         Confirm;
  BOOLEAN         RawDown;
  BOOLEAN         RawUp;

  mGop = NULL;
  Status = gBS->LocateProtocol (
                  &gEfiGraphicsOutputProtocolGuid,
                  NULL,
                  (VOID **)&mGop
                  );
  if (EFI_ERROR (Status) || (mGop == NULL) || (mGop->Mode == NULL) ||
      (mGop->Mode->Info == NULL))
  {
    DEBUG ((DEBUG_WARN, "WatchRebootMode: GOP not available: %r\n", Status));
    return;
  }

  Width  = mGop->Mode->Info->HorizontalResolution;
  Height = mGop->Mode->Info->VerticalResolution;
  if ((Width < 240U) || (Height < 320U) || (Width > 4096U) || (Height > 4096U)) {
    DEBUG (
      (DEBUG_WARN, "WatchRebootMode: unsupported mode %ux%u\n",
       (UINT32)Width, (UINT32)Height)
      );
    return;
  }

  mWidth = Width;
  mHeight = Height;
  mBackBuffer = AllocatePool (
                  Width * Height * sizeof (EFI_GRAPHICS_OUTPUT_BLT_PIXEL)
                  );
  if (mBackBuffer == NULL) {
    DEBUG ((DEBUG_ERROR, "WatchRebootMode: out of memory\n"));
    return;
  }

  Selection    = 0U;
  TimeoutMs    = REBOOT_MODE_TIMEOUT_MS;
  Dirty        = FALSE;
  LastDrawnSelection = 0U;
  LastDrawnSeconds   = (REBOOT_MODE_TIMEOUT_MS + 999U) / 1000U;
  WatchDrawMenu (Selection, LastDrawnSeconds, TRUE);

  //
  // Ignore keys that were already held when the menu appeared, otherwise a
  // key held during boot would immediately move or confirm. If a key looks
  // stuck, continue normal boot after three seconds.
  //
  ReleaseWaitStartMs = WatchNowMs ();
  while (WatchIsKeyDown (VOL_DOWN_REG, VOL_DOWN_BIT) ||
         WatchIsKeyDown (VOL_UP_REG, VOL_UP_BIT))
  {
    if ((WatchNowMs () - ReleaseWaitStartMs) >= 3000U) {
      FreePool (mBackBuffer);
      mBackBuffer = NULL;
      return;
    }

    gBS->Stall (REBOOT_MODE_POLL_US);
  }

  ZeroMem (&VolDownKey, sizeof (VolDownKey));
  ZeroMem (&VolUpKey, sizeof (VolUpKey));
  NowMs                 = WatchNowMs ();
  VolDownKey.RawSinceMs = NowMs;
  VolUpKey.RawSinceMs   = NowMs;
  LastTickMs            = NowMs;

  for (;;) {
    NowMs   = WatchNowMs ();
    RawDown = WatchIsKeyDown (VOL_DOWN_REG, VOL_DOWN_BIT);
    RawUp   = WatchIsKeyDown (VOL_UP_REG, VOL_UP_BIT);
    WatchUpdateKey (&VolDownKey, RawDown, NowMs);
    WatchUpdateKey (&VolUpKey, RawUp, NowMs);

    Confirm = FALSE;
    if (VolDownKey.StableDown && VolUpKey.StableDown) {
      //
      // Both volume keys together act as the select key.
      //
      Confirm = TRUE;
    } else if (VolDownKey.StableDown &&
               ((NowMs - VolDownKey.PressStartMs) >= REBOOT_MODE_LONG_PRESS_MS))
    {
      Confirm = TRUE;
    } else if (VolUpKey.StableDown &&
               ((NowMs - VolUpKey.PressStartMs) >= REBOOT_MODE_LONG_PRESS_MS))
    {
      Confirm = TRUE;
    }

    if (VolDownKey.Released) {
      VolDownKey.Released = FALSE;
      if (!Confirm && !VolUpKey.StableDown) {
        Selection = (Selection + 1U) % REBOOT_MODE_ITEM_COUNT;
        TimeoutMs = REBOOT_MODE_TIMEOUT_MS;
        Dirty     = TRUE;
      }
    }

    if (VolUpKey.Released) {
      VolUpKey.Released = FALSE;
      if (!Confirm && !VolDownKey.StableDown) {
        Selection = (Selection + REBOOT_MODE_ITEM_COUNT - 1U) %
                    REBOOT_MODE_ITEM_COUNT;
        TimeoutMs = REBOOT_MODE_TIMEOUT_MS;
        Dirty     = TRUE;
      }
    }

    if (Confirm) {
      break;
    }

    if (NowMs > LastTickMs) {
      DeltaMs    = NowMs - LastTickMs;
      LastTickMs = NowMs;
      if (Selection == 0U) {
        if (DeltaMs >= TimeoutMs) {
          TimeoutMs = 0U;
        } else {
          TimeoutMs -= (UINTN)DeltaMs;
        }
      } else {
        TimeoutMs = REBOOT_MODE_TIMEOUT_MS;
      }
    }

    if ((Selection == 0U) && (TimeoutMs == 0U)) {
      break;
    }

    if ((Selection == 0U) && (TimeoutMs > 0U)) {
      SecondsLeft = (TimeoutMs + 999U) / 1000U;
      if (SecondsLeft > 9U) {
        SecondsLeft = 9U;
      }
    } else {
      SecondsLeft = 0U;
    }

    if (Dirty || (Selection != LastDrawnSelection) ||
        (SecondsLeft != LastDrawnSeconds))
    {
      WatchDrawMenu (
        Selection,
        SecondsLeft,
        (Selection == 0U) && (TimeoutMs > 0U)
        );
      Dirty              = FALSE;
      LastDrawnSelection = Selection;
      LastDrawnSeconds   = SecondsLeft;
    }

    gBS->Stall (REBOOT_MODE_POLL_US);
  }

  if (Selection == 0U) {
    FreePool (mBackBuffer);
    mBackBuffer = NULL;
    return;
  }

  if (Selection == 1U) {
    WatchRebootWithReason ((UINT32)RESET_REASON_RECOVERY);
  } else if (Selection == 2U) {
    WatchRebootWithReason ((UINT32)RESET_REASON_DOWNLOAD);
  } else {
    WatchPowerOff ();
  }
}
