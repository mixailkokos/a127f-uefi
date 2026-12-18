#include <Uefi.h>
#include <Library/BaseMemoryLib.h>
#include <Library/BitmapLib.h>
#include <Library/KeypadDeviceImplLib.h>
#include <Library/UefiLib.h>
#include <Library/IoLib.h>
#include <Protocol/KeypadDevice.h>
#include <Library/DebugLib.h>

typedef struct {
  KEY_CONTEXT EfiKeyContext;
  UINT32 PioBase;
  UINT32 BankOffset;
  UINT32 PinNum;
} KEY_CONTEXT_PRIVATE;


UINTN gBitmapScanCodes[BITMAP_NUM_WORDS(0x18)]    = {0};
UINTN gBitmapUnicodeChars[BITMAP_NUM_WORDS(0x7f)] = {0};


EFI_KEY_DATA gKeyDataPowerDown = {.Key = {
                                      .UnicodeChar = (CHAR16)'s',
                                  }};

EFI_KEY_DATA gKeyDataPowerUp = {.Key = {
                                    .UnicodeChar = (CHAR16)'e',
                                }};

EFI_KEY_DATA gKeyDataPowerLongpress = {.Key = {
                                           .UnicodeChar = (CHAR16)' ',
                                       }};


#define MS2NS(ms) (((UINT64)(ms)) * 1000000ULL)

STATIC inline VOID
KeySetState(UINT16 ScanCode, CHAR16 UnicodeChar, BOOLEAN Value)
{
  if (ScanCode && ScanCode < 0x18) {
    if (Value)
      BitmapSet(gBitmapScanCodes, ScanCode);
    else
      BitmapClear(gBitmapScanCodes, ScanCode);
  }

  if (UnicodeChar && UnicodeChar < 0x7f) {
    if (Value)
      BitmapSet(gBitmapUnicodeChars, UnicodeChar);
    else
      BitmapClear(gBitmapUnicodeChars, UnicodeChar);
  }
}

STATIC inline BOOLEAN KeyGetState(UINT16 ScanCode, CHAR16 UnicodeChar)
{
  if (ScanCode && ScanCode < 0x18) {
    if (!BitmapTest(gBitmapScanCodes, ScanCode))
      return FALSE;
  }

  if (UnicodeChar && UnicodeChar < 0x7f) {
    if (!BitmapTest(gBitmapUnicodeChars, UnicodeChar))
      return FALSE;
  }

  return TRUE;
}

STATIC inline VOID LibKeyInitializeKeyContext(KEY_CONTEXT *Context)
{
  SetMem(&Context->KeyData, sizeof(Context->KeyData), 0);
  Context->Time      = 0;
  Context->State     = KEYSTATE_RELEASED;
  Context->Repeat    = FALSE;
  Context->Longpress = FALSE;
}

STATIC inline VOID LibKeyUpdateKeyStatus(
    KEY_CONTEXT *Context, KEYPAD_RETURN_API *KeypadReturnApi, BOOLEAN IsPressed,
    UINT64 Delta)
{
  // keep track of the actual state
  KeySetState(
      Context->KeyData.Key.ScanCode, Context->KeyData.Key.UnicodeChar,
      IsPressed);

  // update key time
  Context->Time += Delta;

  switch (Context->State) {
  case KEYSTATE_RELEASED:
    if (IsPressed) {
      // change to pressed
      Context->Time  = 0;
      Context->State = KEYSTATE_PRESSED;
    }
    break;

  case KEYSTATE_PRESSED:
    if (IsPressed) {
      // keyrepeat
      if (Context->Repeat && Context->Time >= MS2NS(200)) {
        KeypadReturnApi->PushEfikeyBufTail(KeypadReturnApi, &Context->KeyData);
        Context->Time   = 0;
        Context->Repeat = TRUE;
      }

      else if (!Context->Longpress && Context->Time >= MS2NS(500)) {
        // Power/select key: synthesized from the Vol+ + Vol- chord on A12
        // (the real power key sits on the PMIC and is not a GPIO key here).
        if (Context->KeyData.Key.UnicodeChar == CHAR_CARRIAGE_RETURN) {
          // Emit Enter on long hold too, never a key combo letter.
          KeypadReturnApi->PushEfikeyBufTail(
              KeypadReturnApi, &Context->KeyData);
          Context->Time   = 0;
          Context->Repeat = TRUE;
        }
        // post first keyrepeat event
        else {
          // only start keyrepeat if we're not doing a combo
          if (!KeyGetState(0, CHAR_CARRIAGE_RETURN)) {
            KeypadReturnApi->PushEfikeyBufTail(
                KeypadReturnApi, &Context->KeyData);
            Context->Time   = 0;
            Context->Repeat = TRUE;
          }
        }

        Context->Longpress = TRUE;
      }
    }

    else {
      if (!Context->Longpress) {
        // we supressed down, so report it now
        KeypadReturnApi->PushEfikeyBufTail(KeypadReturnApi, &Context->KeyData);
        Context->State = KEYSTATE_LONGPRESS_RELEASE;
      }

      else if (Context->Time >= MS2NS(10)) {
        // we reported another key already
        Context->Time      = 0;
        Context->Repeat    = FALSE;
        Context->Longpress = FALSE;
        Context->State     = KEYSTATE_RELEASED;
      }
    }
    break;

  case KEYSTATE_LONGPRESS_RELEASE:
    // change to released
    Context->Time      = 0;
    Context->Repeat    = FALSE;
    Context->Longpress = FALSE;
    Context->State     = KEYSTATE_RELEASED;
    break;

  default:
    ASSERT(FALSE);
    break;
  }
}


STATIC KEY_CONTEXT_PRIVATE KeyContextPower;
STATIC KEY_CONTEXT_PRIVATE KeyContextVolumeUp;
STATIC KEY_CONTEXT_PRIVATE KeyContextVolumeDown;

STATIC KEY_CONTEXT_PRIVATE *KeyList[] = { &KeyContextVolumeDown, &KeyContextVolumeUp, &KeyContextPower };

STATIC BOOLEAN mChordLatched = FALSE;

STATIC inline VOID
LibKeyResetKeyState(KEY_CONTEXT *Context)
{
  KeySetState(
      Context->KeyData.Key.ScanCode, Context->KeyData.Key.UnicodeChar,
      FALSE);
  Context->Time      = 0;
  Context->State     = KEYSTATE_RELEASED;
  Context->Repeat    = FALSE;
  Context->Longpress = FALSE;
}

STATIC BOOLEAN
LibKeyIsPressed(KEY_CONTEXT_PRIVATE *Context)
{
  UINT32 PinAddr  = ((Context->PioBase + Context->BankOffset) + 0x4);
  UINT32 PinState = MmioRead32(PinAddr);

  return (PinState & (1U << Context->PinNum)) == 0;
}

STATIC
VOID KeypadInitializeKeyContextPrivate(KEY_CONTEXT_PRIVATE *Context)
{
  Context->PioBase    = 0;
  Context->BankOffset = 0;
  Context->PinNum     = 0;
}

STATIC
KEY_CONTEXT_PRIVATE *KeypadKeyCodeToKeyContext(UINT32 KeyCode)
{
  if (KeyCode == 114)
    return &KeyContextVolumeDown;
  else if (KeyCode == 115)
    return &KeyContextVolumeUp;
  else if (KeyCode == 116)
    return &KeyContextPower;
  else
    return NULL;
}

RETURN_STATUS
EFIAPI
KeypadDeviceImplConstructor(VOID)
{
  UINTN                Index;
  KEY_CONTEXT_PRIVATE *StaticContext;

  // Reset all keys
  for (Index = 0; Index < (sizeof(KeyList) / sizeof(KeyList[0])); Index++) {
    KeypadInitializeKeyContextPrivate(KeyList[Index]);
  }

  // Configure keys
  // Galaxy A12 (SM-A127F): Volume keys are on GPIO_ALIVE (pinctrl@11850000):
  //   vol down = gpa1-0 (bank offset 0x20, data at +0x04, bit 0)
  //   vol up   = gpa0-7 (bank offset 0x00, data at +0x04, bit 7)
  // The power key is handled by the PMIC, so "power/select" is synthesized
  // from pressing both volume keys together (see GetKeys below).

  // vol down (gpa1-0)
  StaticContext             = KeypadKeyCodeToKeyContext(114);
  StaticContext->PioBase    = 0x11850000;
  StaticContext->BankOffset = 0x20;
  StaticContext->PinNum     = 0;

  // vol up (gpa0-7)
  StaticContext             = KeypadKeyCodeToKeyContext(115);
  StaticContext->PioBase    = 0x11850000;
  StaticContext->BankOffset = 0x00;
  StaticContext->PinNum     = 7;

  // power (synthesized from vol+ & vol- chord, no direct GPIO)
  StaticContext             = KeypadKeyCodeToKeyContext(116);
  StaticContext->PioBase    = 0;
  StaticContext->BankOffset = 0;
  StaticContext->PinNum     = 0;

  return RETURN_SUCCESS;
}

EFI_STATUS EFIAPI KeypadDeviceImplReset(KEYPAD_DEVICE_PROTOCOL *This)
{
  LibKeyInitializeKeyContext(&KeyContextVolumeDown.EfiKeyContext);
  KeyContextVolumeDown.EfiKeyContext.KeyData.Key.ScanCode = SCAN_DOWN;

  LibKeyInitializeKeyContext(&KeyContextVolumeUp.EfiKeyContext);
  KeyContextVolumeUp.EfiKeyContext.KeyData.Key.ScanCode = SCAN_UP;

  LibKeyInitializeKeyContext(&KeyContextPower.EfiKeyContext);
  KeyContextPower.EfiKeyContext.KeyData.Key.UnicodeChar = CHAR_CARRIAGE_RETURN;

  mChordLatched = FALSE;

  return EFI_SUCCESS;
}

EFI_STATUS KeypadDeviceImplGetKeys(
    KEYPAD_DEVICE_PROTOCOL *This, KEYPAD_RETURN_API *KeypadReturnApi,
    UINT64 Delta)
{
    BOOLEAN RawVolumeDown;
    BOOLEAN RawVolumeUp;
    BOOLEAN ChordHeld;
    BOOLEAN SuppressVolume;

    // Read both volume keys first so the chord is seen in the same poll.
    RawVolumeDown = LibKeyIsPressed(&KeyContextVolumeDown);
    RawVolumeUp   = LibKeyIsPressed(&KeyContextVolumeUp);
    ChordHeld     = RawVolumeDown && RawVolumeUp;

    // Keep suppressing volume keys until both are released, otherwise lifting
    // the fingers one after another would emit a stray volume event.
    if (ChordHeld) {
        mChordLatched = TRUE;
    } else if (!RawVolumeDown && !RawVolumeUp) {
        mChordLatched = FALSE;
    }

    SuppressVolume = ChordHeld || mChordLatched;

    if (SuppressVolume) {
        // Drop any half-finished single-key press so the chord is a clean Enter.
        LibKeyResetKeyState(&KeyContextVolumeDown.EfiKeyContext);
        LibKeyResetKeyState(&KeyContextVolumeUp.EfiKeyContext);
        LibKeyUpdateKeyStatus(
            &KeyContextPower.EfiKeyContext, KeypadReturnApi, ChordHeld, Delta);
        return EFI_SUCCESS;
    }

    LibKeyUpdateKeyStatus(
        &KeyContextVolumeDown.EfiKeyContext, KeypadReturnApi, RawVolumeDown,
        Delta);
    LibKeyUpdateKeyStatus(
        &KeyContextVolumeUp.EfiKeyContext, KeypadReturnApi, RawVolumeUp, Delta);
    LibKeyUpdateKeyStatus(
        &KeyContextPower.EfiKeyContext, KeypadReturnApi, FALSE, Delta);

    return EFI_SUCCESS;
}

