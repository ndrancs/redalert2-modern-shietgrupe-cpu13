// SPDX-License-Identifier: GPL-3.0-or-later
// YR functions no unit in the tree defines, written from gamemd.exe itself (the disassembly at
// the address functions.csv gives). They replace link-closure traps reached on the way to the menu.
#include <windows.h>

// UI::FocusOnWindow(HWND) (gamemd.exe 0x00622800, 32 bytes): show the dialog and bring it to the
// foreground, then let the input manager update its key state:
//   622800: push $1 ; push window ; call *ShowWindow (IAT 0x7e1498)
//   62280c: push window ; call *SetForegroundWindow (IAT 0x7e14d0)
//   622813: mov InputManagerClass::Instance (0x87f770), %ecx ; call InputManagerClass::DoSomething
// DoSomething (0x0054F720) is still a closure trap (and its 0x005D4D50 helper unnamed), so the
// input-manager call is not made yet: it would trap on a possibly unset Instance.
namespace UI {
void FocusOnWindow(HWND window);
}

void UI::FocusOnWindow(HWND window)
{
	ShowWindow(window, SW_SHOWNORMAL);
	SetForegroundWindow(window);
}

// UI::CenterWindow(HWND): netdlg2.cpp declares and calls it; gamemd 0x00777060 is the tree's
// Center_Window_Within_Window (winfix.h:59, winfix.cpp). Forward (it calls its two-argument
// overload, never CenterWindow, so no recursion).
void Center_Window_Within_Window(HWND window);

namespace UI {
void CenterWindow(HWND window);
}

void UI::CenterWindow(HWND window)
{
	Center_Window_Within_Window(window);
}
