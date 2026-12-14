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
