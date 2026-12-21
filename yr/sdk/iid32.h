/* SPDX-License-Identifier: GPL-3.0-or-later */
/* The MIDL *_i.c units (vendor/ra2-rebuild/include) include midliid.h, which types IID with
   `unsigned long` - 8 bytes on LP64 - while the units that reference those ids use the Windows
   headers' 32-bit GUID. Defining the guards first keeps midliid.h's struct out; this one has the
   Windows layout (Data1, Data2, Data3, Data4 as a 4, 2, 2 and 8 byte field). */
#ifndef __IID_DEFINED__
#define __IID_DEFINED__
typedef struct _RA2_IID32
{
	unsigned int x;
	unsigned short s1;
	unsigned short s2;
	unsigned char c[8];
} IID;
#endif

#ifndef CLSID_DEFINED
#define CLSID_DEFINED
typedef IID CLSID;
#endif
