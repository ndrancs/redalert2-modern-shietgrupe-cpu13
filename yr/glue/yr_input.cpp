// SPDX-License-Identifier: GPL-3.0-or-later
// YR functions no unit in the tree defines, written from gamemd.exe itself.
#include "always.h"
#include "keyboard.h"

// restate.cpp declares InputManagerClass locally and calls DoSomething around the
// mission-restart dialog; gamemd 0x0054F720 is the tree's WWKeyboardClass::Clear
// (keyboard.cpp). InputManagerClass::Instance is the keyboard object: globals.tsv maps
// 0x0087F770 to both ?Instance@InputManagerClass@@2PAV1@A and ?Keyboard@@3PAUKeyboardClass@@A,
// and KeyboardClass derives from WWKeyboardClass (keyboard.h), so the cast is an upcast.
// Clear never calls DoSomething, so there is no recursion.
class InputManagerClass {
	public:
		static InputManagerClass * Instance;
		void DoSomething(void);
};

void InputManagerClass::DoSomething(void)
{
	((WWKeyboardClass *)Instance)->Clear();
}
