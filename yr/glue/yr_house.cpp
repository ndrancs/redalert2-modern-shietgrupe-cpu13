// SPDX-License-Identifier: GPL-3.0-or-later
// YR functions no unit in the tree defines, written from gamemd.exe itself.
#include "always.h"
#include "house.h"

// HouseClass::IonSensitivesShouldBeOffline(void) const (gamemd.exe 0x0053A130, 3 bytes):
//   xorb %al, %al ; ret
// The ion cannon's flash disables ion-sensitive units while it is in the air; in the shipped
// game this query always answers false (the flash is driven elsewhere), so it does here too.
bool HouseClass::IonSensitivesShouldBeOffline(void) const
{
	return(false);
}
