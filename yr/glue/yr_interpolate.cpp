// SPDX-License-Identifier: GPL-3.0-or-later
// Asm_Interpolate, Asm_Interpolate_Line_Double and Asm_Interpolate_Line_Interpolate
// (winasm.asm; YR 0x007E0001, 0x007E00A6, 0x007E01FB) as C.
// Transliterations of the assembly, verified against an instruction-level emulation.
#include "always.h"
#include <stdint.h>
#include <string.h>
#include "interpal.h"

// interpal.cpp defines it; interpal.h does not declare it.
extern "C" unsigned char PaletteInterpolationTable[SIZE_OF_PALETTE][SIZE_OF_PALETTE];

namespace {

// The inner conversion shared by all three routines: two source pixels
// become four destination pixels [s0, T(s0,s1), s1, T(s1,s2)].
inline uint32_t Interpolate_Pair(uint32_t eax)
{
	union { uint32_t v; unsigned char b[4]; } ebx;
	uint32_t edx = eax & 0xFFFF;
	ebx.v = (eax >> 8) | (eax << 24);                                       // ror ebx,8
	ebx.b[0] = PaletteInterpolationTable[(edx >> 8) & 0xFF][edx & 0xFF];    // mov bl,[edx+tbl]
	ebx.b[1] = (unsigned char)(eax >> 8);                                   // mov bh,ah
	eax &= 0x000FFFF00;
	ebx.v = (ebx.v >> 8) | (ebx.v << 24);                                   // ror ebx,8
	eax >>= 8;
	ebx.b[1] = PaletteInterpolationTable[(eax >> 8) & 0xFF][eax & 0xFF];    // mov bh,[eax+tbl]
	ebx.v = (ebx.v >> 16) | (ebx.v << 16);                                  // ror ebx,16
	return ebx.v;
}

// The last two source pixels of a row: [s0, T(s0,s1), s1, 0].
inline void Interpolate_Tail(unsigned char const *& esi, unsigned char *& edi)
{
	uint32_t eax = (uint32_t)esi[0] | ((uint32_t)esi[1] << 8);
	*edi++ = (unsigned char)eax;
	esi += 2;
	*edi++ = PaletteInterpolationTable[(eax >> 8) & 0xFF][eax & 0xFF];
	*edi++ = (unsigned char)(eax >> 8);
	*edi = 0;
}

} // namespace

extern "C" void __cdecl Asm_Interpolate(unsigned char * src_ptr, unsigned char * dest_ptr,
                                        int lines, int src_width, int dest_width)
{
	unsigned char * old_dest = dest_ptr;
	unsigned char const * esi = src_ptr;
	unsigned int height = (unsigned int)lines;
	do {
		unsigned int count = ((unsigned int)src_width - 2) >> 1;
		unsigned char * edi = old_dest;
		do {                                    // runs once even when count wraps
			uint32_t eax;
			memcpy(&eax, esi, sizeof(eax));
			esi += 2;
			uint32_t ebx = Interpolate_Pair(eax);
			memcpy(edi, &ebx, sizeof(ebx));
			edi += 4;
		} while (--count != 0);
		Interpolate_Tail(esi, edi);
		old_dest += dest_width;
	} while (--height != 0);
}

extern "C" void __cdecl Asm_Interpolate_Line_Double(unsigned char * src_ptr, unsigned char * dest_ptr,
                                                    int lines, int src_width, int dest_width)
{
	static uint32_t LineBuffer[640];             // 0x00879124 in gamemd.exe
	unsigned char * old_dest = dest_ptr;
	unsigned char const * esi = src_ptr;
	unsigned int height = (unsigned int)lines;
	do {
		unsigned int count = ((unsigned int)src_width - 2) >> 1;
		unsigned char * edi = old_dest;
		unsigned char * buf = (unsigned char *)LineBuffer;
		do {
			uint32_t eax;
			memcpy(&eax, esi, sizeof(eax));
			esi += 2;
			uint32_t ebx = Interpolate_Pair(eax);
			memcpy(edi, &ebx, sizeof(ebx));
			memcpy(buf, &ebx, sizeof(ebx));
			edi += 4;
			buf += 4;
		} while (--count != 0);
		{
			uint32_t eax = (uint32_t)esi[0] | ((uint32_t)esi[1] << 8);
			*edi++ = (unsigned char)eax;
			*buf++ = (unsigned char)eax;
			esi += 2;
			unsigned char t = PaletteInterpolationTable[(eax >> 8) & 0xFF][eax & 0xFF];
			*edi++ = t;
			*buf++ = t;
			*edi++ = (unsigned char)(eax >> 8);
			*buf++ = (unsigned char)(eax >> 8);
			*edi = 0;
			*buf = 0;
		}
		unsigned int half = (unsigned int)dest_width >> 1;
		old_dest += half;
		memcpy(old_dest, LineBuffer, ((unsigned int)src_width >> 1) * sizeof(uint32_t));
		old_dest += half;
	} while (--height != 0);
}

namespace {

void Interpolate_Single_Line(unsigned char * source_ptr, unsigned char * dest_ptr, int source_width)
{
	unsigned int count = ((unsigned int)source_width - 2) >> 1;
	unsigned char const * esi = source_ptr;
	unsigned char * edi = dest_ptr;
	do {
		uint32_t eax;
		memcpy(&eax, esi, sizeof(eax));
		esi += 2;
		uint32_t ebx = Interpolate_Pair(eax);
		memcpy(edi, &ebx, sizeof(ebx));
		edi += 4;
	} while (--count != 0);
	Interpolate_Tail(esi, edi);
}

void Interpolate_Between_Lines(unsigned char const * source1, unsigned char const * source2,
                               unsigned char * destination, int source_width)
{
	unsigned char const * esi = source1;
	unsigned char const * ebx = source2;
	unsigned char * edi = destination;
	unsigned int count = (unsigned int)source_width * 2;
	do {
		unsigned int eax = (unsigned int)*esi++ | ((unsigned int)*ebx++ << 8);
		*edi++ = PaletteInterpolationTable[(eax >> 8) & 0xFF][eax & 0xFF];
	} while (--count != 0);
}

} // namespace

extern "C" void __cdecl Asm_Interpolate_Line_Interpolate(unsigned char * src_ptr, unsigned char * dest_ptr,
                                                        int lines, int src_width, int dest_width)
{
	static uint32_t TopLine[640];                // 0x00877D20 in gamemd.exe
	static uint32_t BottomLine[640];             // 0x00878720
	static uint32_t LineBuffer[640];             // 0x00879124
	unsigned char * old_dest = dest_ptr;
	unsigned char * next_line = (unsigned char *)TopLine;
	unsigned char * last_line = (unsigned char *)BottomLine;
	unsigned int pixel_count = (unsigned int)src_width >> 1;
	unsigned int half_width = (unsigned int)dest_width >> 1;   // shr [dest_width],1
	unsigned int height = (unsigned int)lines;

	Interpolate_Single_Line(src_ptr, next_line, src_width);
	src_ptr += src_width;
	{ unsigned char * t = next_line; next_line = last_line; last_line = t; }   // Lineswp
	--height;
	do {
		Interpolate_Single_Line(src_ptr, next_line, src_width);
		Interpolate_Between_Lines(last_line, next_line, (unsigned char *)LineBuffer, src_width);
		memcpy(old_dest, last_line, pixel_count * sizeof(uint32_t));
		memcpy(old_dest + half_width, LineBuffer, pixel_count * sizeof(uint32_t));
		old_dest += 2 * half_width;
		src_ptr += src_width;
		{ unsigned char * t = next_line; next_line = last_line; last_line = t; }
	} while (--height != 0);
	Interpolate_Single_Line(src_ptr, next_line, src_width);
	memcpy(old_dest, next_line, pixel_count * sizeof(uint32_t));
}
