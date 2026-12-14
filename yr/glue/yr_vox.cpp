// SPDX-License-Identifier: GPL-3.0-or-later
// YR functions no unit in the tree defines, written from the tree's own twins.
#include "always.h"
#include "vox.h"

// vox.h declares Speech_Name and taction.cpp calls it; gamemd 0x00752460 is the tree's
// FUN_00752460 (vox.cpp:175), the VoxArray name lookup. Forward (it only reads VoxArray and
// returns "none", so no recursion).
char const * __fastcall FUN_00752460(int index);

char const * Speech_Name(VoxType speech)
{
	return FUN_00752460((int)speech);
}
