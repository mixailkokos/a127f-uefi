/** @file
  Galaxy Watch-style Reboot Mode menu for Galaxy A12 (SM-A127F).

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#ifndef WATCH_REBOOT_MODE_H_
#define WATCH_REBOOT_MODE_H_

#include <Uefi.h>

/**
  Show the Reboot Mode menu and wait for the user to choose an action.

  Returns only when "Continue to normal boot" is selected (by key press or
  timeout). Recovery/Download/Power Off reset or power off the phone and do
  not return.
**/
VOID
EFIAPI
WatchRebootModeMenu (
  VOID
  );

#endif
