// SPDX-License-Identifier: GPL-3.0-or-later
// YR functions no unit in the tree defines, written from the tree's own twins.
// They replace link-closure traps reached on the way to the menu.
#include <windows.h>

// OwnerDraw::WideToCharString(char*, wchar_t const*, int) (the RA2 twin is vendor/ra2-rebuild/src/
// strtable.cpp:867, RA2 0x006FA0F0): narrows a wide string into dest, at most limit characters
// (-1 for no limit), cutting each character's high byte; the result is NUL-terminated. The
// symbol says it returns the text but the original's code leaves no result.
namespace OwnerDraw {
void WideToCharString(char *dest, wchar_t const *source, int limit);
}

void OwnerDraw::WideToCharString(char *dest, wchar_t const *source, int limit)
{
	while (*source != 0 && limit != 0) {
		*dest++ = (char)*source++;
		if (limit != -1) {
			limit--;
		}
	}
	*dest = 0;
}

// OwnerDraw::DrawItem(LPDRAWITEMSTRUCT): netdlg2.cpp and wonline.cpp declare it locally (27
// call sites); gamemd 0x006213A0 is the tree's OwnerDraw::Draw_Item (ownrdraw.h:146,
// ownrdraw.cpp). Forward to that one body (it never calls DrawItem, so no recursion).
namespace OwnerDraw {
void DrawItem(LPDRAWITEMSTRUCT item);
void Draw_Item(LPDRAWITEMSTRUCT item);
}

void OwnerDraw::DrawItem(LPDRAWITEMSTRUCT item)
{
	Draw_Item(item);
}
