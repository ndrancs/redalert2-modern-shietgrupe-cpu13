// SPDX-License-Identifier: GPL-3.0-or-later
// DisplayClass::ProcessClickCoords: display.h declares it and display.cpp calls it, but
// gamemd.exe has exactly one function at 0x00692300 and its symbol is
// ScrollClass::Resolve_Point (vendor/ra2-decomp/data/manifest.csv). Map is a MouseClass, and
// MouseClass derives from ScrollClass, so the call sites are really Map.Resolve_Point - the
// decomp already implements it in src/scroll.cpp and house.cpp:2260 calls it that way.
// Forward to that one implementation instead of carrying a second copy of the code.
#include "always.h"
#include "display.h"
#include "mouse.h"
#include "scroll.h"
#include "_map.h"

bool DisplayClass::ProcessClickCoords(Point2D * src, Cell * cell, Coord * coord, ObjectClass ** target, unsigned char * a5, unsigned char * a6)
{
	return Map.Resolve_Point(*src, *cell, *coord, *target, *(bool *)a5, *(bool *)a6);
}
