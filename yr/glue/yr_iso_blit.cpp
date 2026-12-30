// SPDX-License-Identifier: GPL-3.0-or-later
// Iso_Blit_Asm2, YR 0x007C61CF (vendor/ra2-decomp/src/isoasm.asm:234), as C.
// A transliteration of the assembly, verified against the C++ fallback (Draw_Tile).
#include "always.h"
#include <stdint.h>
#include <string.h>
#include "isotype.h"

// isotype.cpp:1191 (file-local there). This copy must stay token-identical to it: the
// function is extern "C" with one pointer argument, so only the layout is shared.
struct IsoBlitState {
	unsigned char const *SrcPixel;
	unsigned char const *SrcDepth;
	unsigned short *PixelTranslate;
	unsigned short *DepthPtr;
	unsigned short *AlphaPtr;
	unsigned short *DestPtr;
	unsigned short *LightRemap;
	unsigned short *RowSrcOffset;
	unsigned char *RowStartCol;
	unsigned char *RowRunLength;
	unsigned char const *ImageBase;
	unsigned char const *DepthBase;
	unsigned short *RowDest;
	unsigned short *RowDepth;
	unsigned short *RowAlpha;
	signed int SpanWidth;
	signed int SpanHeight;
	signed int ClipLeft;
	signed int ClipTop;
	unsigned int BaseDepth;
	unsigned int DepthWidth;
	unsigned int AlphaWidth;
	unsigned int SurfacePitch;
	unsigned int ImageRowStep;
	unsigned int FillDepth;
	unsigned int FogColor;
	unsigned short HalfbrightMask;
};

extern "C" void __cdecl Iso_Blit_Asm2(IsoBlitState *state)
{
	unsigned char const * __restrict src = state->SrcPixel;         // asm +0x4C
	unsigned char const * __restrict zsrc = state->SrcDepth;        // asm +0x50
	unsigned short * __restrict depth = state->DepthPtr;            // asm +0x40
	unsigned short * __restrict alpha = state->AlphaPtr;            // asm +0x44
	unsigned short * __restrict dest = state->DestPtr;              // asm +0x48
	unsigned short const * __restrict palette = state->PixelTranslate; // asm +0x58
	unsigned short const * __restrict shade = state->LightRemap;    // asm +0x90
	unsigned int depth_bias = state->BaseDepth;          // asm +0x10
	unsigned int depth_stride = state->DepthWidth;       // asm +0x14 (words)
	unsigned int alpha_stride = state->AlphaWidth;       // asm +0x18 (words)
	unsigned int surface_stride = state->SurfacePitch;   // asm +0x1C (bytes)
	unsigned int source_stride = state->ImageRowStep;    // asm +0x20 (bytes)
	unsigned char width = (unsigned char)state->SpanWidth;   // asm +0x00 (byte)
	unsigned char height = (unsigned char)state->SpanHeight; // asm +0x04 (byte)
	unsigned char row = 0;

	do {                                            // runs once even if height == 0
		unsigned char col = 0;
		do {
			if ((signed char)(col + 8) <= (signed char)width && col <= 119) {
				uint64_t run = 0;
				memcpy(&run, src, 8);
				if (run == 0) {
					src += 8;
					zsrc += 8;
					depth += 8;
					alpha += 8;
					dest += 8;
					col += 8;
					continue;
				}
			}
			unsigned char pixel = *src++;
			if (pixel != 0) {
				unsigned short newdepth = (unsigned short)(*zsrc + depth_bias);
				if (newdepth < *depth) {             // cmpw (%edx),%bx ; jae skip
					*depth = newdepth;
					unsigned short index = *alpha;
					unsigned short color = shade[index];
					color = (unsigned short)((color & 0xFF00) | pixel);  // movb %al,%dl
					*dest = palette[color];
				}
			}
			++col;
			++depth;
			++alpha;
			++dest;
			++zsrc;
		} while ((signed char)col < (signed char)width);
		dest = (unsigned short *)((unsigned char *)dest + surface_stride);
		depth += depth_stride;
		alpha += alpha_stride;
		src += source_stride;
		zsrc += source_stride;
		++row;
	} while ((signed char)row < (signed char)height);

	state->SrcPixel = src;
	state->SrcDepth = zsrc;
	state->DepthPtr = depth;
	state->AlphaPtr = alpha;
	state->DestPtr = dest;
}
