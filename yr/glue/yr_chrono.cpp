// SPDX-License-Identifier: GPL-3.0-or-later
// YR functions no unit in the tree defines, written from gamemd.exe itself (the disassembly at
// the address functions.csv gives). They replace link-closure traps reached on the way to the menu.

// ChronoScreenEffect::Active (gamemd.exe 0x0053BAD0, 14 bytes): whether the chrono screen effect
// is running, the state int at 0x00A9FAB0 (read by Start/Update, and by lightcon.cpp's lighting):
//   53bad0: movl 0xa9fab0, %ecx ; xorl %eax, %eax ; testl %ecx, %ecx ; setne %al ; retl
struct ChronoScreenEffect { static bool Active(void); };
extern int DAT_00A9FAB0;

bool ChronoScreenEffect::Active(void)
{
	return DAT_00A9FAB0 != 0;
}

// NukeFlash::IsFadingIn / IsFadingOut (gamemd.exe 0x0053A110 / 0x0053A120, 15 bytes each): the
// nuke flash state at NukeFlash::Status (0x00A9FABC; 1 fading in, 2 fading out, set by FadeIn/FadeOut):
//   53a110: movl 0xa9fabc, %ecx ; xorl %eax, %eax ; cmpl $0x1, %ecx ; sete %al ; retl
//   53a120: ... cmpl $0x2, %ecx ...
struct NukeFlash { static int Status; static bool IsFadingIn(void); static bool IsFadingOut(void); };

bool NukeFlash::IsFadingIn(void)
{
	return NukeFlash::Status == 1;
}

bool NukeFlash::IsFadingOut(void)
{
	return NukeFlash::Status == 2;
}

// PsyDom::Active (gamemd.exe 0x0053B400, 11 bytes): whether the psychic dominator effect runs,
// the state at PsyDom::Status (0x00A9FAC0, set by Start/Update):
//   53b400: movl 0xa9fac0, %eax ; testl %eax, %eax ; setne %al ; retl
struct PsyDom { static int Status; static bool Active(void); };

bool PsyDom::Active(void)
{
	return PsyDom::Status != 0;
}
