// SPDX-License-Identifier: GPL-3.0-or-later
// The native YR build's second prelude (lane Y1), after ra2port/prelude.hpp: the host's C
// library types first, then the switches that make the mingw-w64 Win32/DirectX headers
// (build/yr-native/mingw, yr/tools/yr_sdk.py) take them instead of declaring their own.
#ifndef YR_NATIVE_PRELUDE_H
#define YR_NATIVE_PRELUDE_H
#ifdef __MINGW32__
// The x86_64 Windows build (lane Y13): LLP64's long is 32 bits, VC6's width, and the Win32 headers,
// the C library and clang's MS intrinsics all say long; the YR units' RA2_LONG (the port rewrites'
// long) is spelt long there too, so their types are the headers' (yr_sdk.py keeps long).
#define RA2_LONG long
#define RA2_ULONG unsigned long
#endif
#include <stddef.h>
#include <stdint.h>
#include "ra2port/phase_timer.hpp"
#include <stdarg.h>
#include <sys/types.h>
#include <time.h>
#if defined(__ANDROID__) || defined(ANDROID)
// llvm-mingw's corecrt_wconio.h names wint_t before any code includes a wide
// CRT header. NDK libc++ (r27+) disables wide characters, so its <wchar.h>/<wctype.h>
// error out; provide the minimal typedefs the Win32 headers need instead.
#ifndef _WINT_T
typedef unsigned int wint_t;
#define _WINT_T
#endif
#ifndef WEOF
#define WEOF ((wint_t)-1)
#endif
// MSVC's stack allocation helpers (comip.h, the COM smart pointers): bionic has none,
// and the mingw headers' own ones are not in this tree after the SDK rewrite.
#ifndef _malloca
#define _malloca(size) __builtin_alloca(size)
#define _freea(block) ((void)(block))
#endif
// Android's LP64 Clang builtin signatures use long for these 64-bit bit-test
// intrinsics, while llvm-mingw's x86 declarations use long long. The YR tree
// does not call these x86-only intrinsics on arm64, so keep their declarations
// out of the generated Win32 header just as the Linux dialect does.
#define __INTRINSIC_DEFINED__interlockedbittestandset64
#define __INTRINSIC_DEFINED__interlockedbittestandreset64
#define __INTRINSIC_DEFINED__InterlockedAnd64
#define __INTRINSIC_DEFINED__InterlockedOr64
#define __INTRINSIC_DEFINED__InterlockedXor64
#define __INTRINSIC_DEFINED__InterlockedIncrement64
#define __INTRINSIC_DEFINED__InterlockedDecrement64
#define __INTRINSIC_DEFINED__InterlockedExchange64
#define __INTRINSIC_DEFINED__InterlockedExchangeAdd64
#define __INTRINSIC_DEFINED__bittest64
#define __INTRINSIC_DEFINED__bittestandcomplement64
#define __INTRINSIC_DEFINED__bittestandreset64
#define __INTRINSIC_DEFINED__bittestandset64
#endif
// The C runtime types are the host's (mingw's corecrt.h skips each one it finds defined).
#define _SIZE_T_DEFINED
#define _SSIZE_T_DEFINED
#define _RSIZE_T_DEFINED
typedef size_t rsize_t;
#define _INTPTR_T_DEFINED
#define _UINTPTR_T_DEFINED
#define _PTRDIFF_T_DEFINED
#define _WCHAR_T_DEFINED
#define _WCTYPE_T_DEFINED
#define _TIME_T_DEFINED
#define _OFF_T_DEFINED
#define _OFF64_T_DEFINED
typedef long long _off64_t;
#if !defined(__off64_t_defined) && !defined(__ANDROID__)   // (Linux: glibc's own, a long, from <sys/types.h> above;
                                                         // bionic's is always there, unguarded)
typedef long long off64_t;
#endif
#if defined(__ANDROID__)
// Android (lane A1): bionic has struct timespec and itimerspec (<time.h> above), which mingw's sys/timeb.h defines
// unless this is set.
#define _TIMESPEC_DEFINED 1
#endif
#if defined(__linux__) && !defined(__ANDROID__)
// The x86_64 Linux build (lane L2): wint_t is glibc's, from <wchar.h> (mingw's corecrt_wconio.h names it; the
// macOS SDK's <sys/types.h> brings it), and clang's <mm_malloc.h>, which the Win32 headers reach through
// <intrin.h>, takes the POSIX branch: under _WIN32 it calls _aligned_malloc, which glibc does not have.
#include <wchar.h>
#include <wctype.h>
#pragma push_macro("_WIN32")
#undef _WIN32
#include <mm_malloc.h>
#pragma pop_macro("_WIN32")
// glibc's <malloc.h> comes before mingw's (-idirafter), so comip.h's _malloca/_freea are not defined: a stack
// allocation as mingw's for its small sizes (lane L1).
#define _malloca(size) __builtin_alloca(size)
#define _freea(p) ((void)(p))
#endif
#ifndef __MINGW32__
typedef int _off_t;   // (Windows: the toolchain's own, a 32-bit long)
#endif
#define _VA_LIST_DEFINED
// No inline C-runtime helpers from the mingw headers (stralign.h, ...): they call its own CRT.
#define __CRT__NO_INLINE 1
#define __GNUC_VA_LIST
typedef va_list __gnuc_va_list;
// Win64 headers (LLP64): pointer-sized WPARAM/LPARAM/handles, as the RA2 native tree (--win64-params).
// VC6 keeps the old calling-convention keywords (the prelude empties __cdecl and friends).
#define cdecl
#define pascal
#ifndef _WIN64
#define _WIN64 1
#endif

// The C++ Interlocked overloads take unsigned and RA2_ULONG, the same type here.
#define MICROSOFT_WINDOWS_WINBASE_H_DEFINE_INTERLOCKED_CPLUSPLUS_OVERLOADS 0
// The window-data indexes the Win64 headers name DWLP_/GWLP_ only; the YR tree uses the Win32
// names (the RA2 tree's port rewrites turn these calls into ra2port_set/get_dialog_user and
// ra2port_set/get_window_ptr, which keep pointer-sized values).
#define DWL_MSGRESULT 0
#define DWL_DLGPROC 4
#define DWL_USER 8
#define GWL_WNDPROC (-4)
#define GWL_HINSTANCE (-6)
#define GWL_HWNDPARENT (-8)
#define GWL_USERDATA (-21)

#include "yr_crt.h"
#endif
