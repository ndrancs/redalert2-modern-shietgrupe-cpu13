// SPDX-License-Identifier: GPL-3.0-or-later
// YR functions no unit in the tree defines, written from the tree's own twins.
#include "always.h"
#include "coord.h"
#include "lightstorm.h"

// lightstorm.h declares LightningStorm::PrintMessage and PsyDom::PrintMessage;
// super.cpp's SuperClass::Discharged calls them. gamemd 0x0053AE00 / 0x0053B410 are the
// tree's FUN_0053AE00 / FUN_0053B410 (ion.cpp), which build the
// "Msg:LightningStormActive" / "Msg:DominatorActive" messages. Forward (neither body calls
// PrintMessage, so no recursion).
void FUN_0053AE00(void);
void FUN_0053B410(void);

void LightningStorm::PrintMessage(void)
{
	FUN_0053AE00();
}

void PsyDom::PrintMessage(void)
{
	FUN_0053B410();
}
