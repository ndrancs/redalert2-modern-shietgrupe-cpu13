// SPDX-License-Identifier: GPL-3.0-or-later
// The x86_64 Linux build's forced include (lane L10), first in every unit that reads the recovered
// trees' Win32 headers: the Red Alert 2 units (ra2/tools/ra2_probe.py --target linux), the Yuri's
// Revenge units and the src-based glue (CMakeLists.txt's ra2_dialect), and the save-layout dumps
// (ra2/tools/ra2_original_layouts.py, tools/original_layouts.py linux64). It plays the part
// platform/win/dialect_win.hpp plays for the Windows build: the VC6 dialect (-D_WIN32, a faked
// __GNUC__ 4.2) meets the mingw-w64 headers and glibc together, and the collisions are settled here
// in one place instead of in compiler flags and per-header patches. On the Mac they do not arise: the
// macOS SDK's headers do not read _WIN32 or __GNUC__, and winnt.h's x86 blocks are compiled out on
// arm64. Approach from aquasock's Linux port (github.com/aquasock/redalert2-modern, GPL-3.0-or-later).
//
// What stays elsewhere. In the generated headers (yr/tools/yr_sdk.py), because each is a declaration
// inside them that no macro reaches: winnt.h's _rotl64/_rotr64 (declared between push_macro and
// pop_macro, so a #define cannot rename them) and Winsock's select (its fd_set is the rewritten
// ra2ws_fd_set, glibc's <sys/select.h> declares the host's). In yr/sdk/yr_prelude.h, because it has to
// come after ra2port/prelude.hpp: clang's <mm_malloc.h> read with _WIN32 hidden (its POSIX branch,
// posix_memalign, instead of the MS CRT's _aligned_malloc). Read here, first, its <stdlib.h> met
// glibc's wchar_t declarations before the prelude had made wchar_t a type (-fno-wchar). aquasock's
// port declares _aligned_malloc/_aligned_free here and defines them in port/src/crt.cpp instead; the
// POSIX branch needs nothing from the port.
#ifndef RA2_DIALECT_LINUX_HPP
#define RA2_DIALECT_LINUX_HPP
// Android (lane A1) reads it too: arm64 on bionic, where the x86_64 intrinsics below are never read.
#if !defined(__linux__) || !(defined(__x86_64__) || (defined(__ANDROID__) && defined(__aarch64__)))
#error "platform/linux/dialect_linux.hpp is for the x86_64 Linux and arm64 Android builds"
#endif

// glibc's <sys/cdefs.h> gives its C++ inline wrappers (string.h's memchr, ... at -O2) GNU inline
// semantics only where the compiler says it has them, and clang's MS mode leaves this macro out as it
// does __GNUC__ (which the dialect fakes as 4.2): without it __extern_always_inline is never defined
// and the <string.h>/<stdlib.h> overloads do not parse. (Was -D__GNUC_GNU_INLINE__=1, lane L2.)
#define __GNUC_GNU_INLINE__ 1

#if defined(__ANDROID__)
// Bionic's <limits.h> ends in #include_next <limits.h>, which finds mingw's after the C library's (-idirafter) and
// with it corecrt.h's 32-bit size_t and intptr_t. glibc's never reads it (its include_next is GCC's only): marked as
// read, as on Linux the C library's and clang's limits are the ones the units see.
#define _INC_LIMITS 1
// The NDK's libc++ specialises __libcpp_is_integral for wchar_t and unsigned short both, one type
// in the units (-fno-wchar, prelude.hpp). Tell libc++ its wide characters are off before <__config>
// and <__type_traits/is_integral.h> are first read (prelude.hpp defines the same macro): the wchar_t
// specialisation is then left out and its include guard keeps it so. wchar_t is not a builtin type
// under -fno-wchar, so provide the VC6 typedef first (prelude will see RA2_WCHAR_T_DEFINED).
#ifndef _LIBCPP_HAS_NO_WIDE_CHARACTERS
#define _LIBCPP_HAS_NO_WIDE_CHARACTERS 1
#endif
#ifndef RA2_WCHAR_T_DEFINED
typedef unsigned short wchar_t;
#define RA2_WCHAR_T_DEFINED
#endif
#include <stddef.h>  // char16_t/char32_t for is_integral.h (with wchar_t already the VC6 typedef)
#if !defined(_LIBCPP_CXX03_LANG)
// -fms-compatibility hides clang's char16_t/char32_t keywords; libc++'s __config only
// typedefs them in its C++03 branch, while is_integral.h names them unconditionally.
typedef __char16_t char16_t;
typedef __char32_t char32_t;
#endif
#include <__config>
#include <__type_traits/is_integral.h>
#endif

// clang's MS builtins of 64-bit operands take int64_t, a long on LP64 Linux (a long long on Darwin
// and Windows), and mingw's x86_64 declarations of them in psdk_inc/intrin-impl.h (unsigned __int64,
// a long long) conflict. Marked as defined, the header leaves them to clang's own builtins; no unit
// names any of them (a VC6 target has no 64-bit interlocked), and the arm64 Mac never reads the
// x86_64 block. (Was a prepend to the generated intrin-impl.h, yr_sdk.py, lane L2.)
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

// Older glibc (2.35, Ubuntu 22.04's) refuses, in <sys/cdefs.h>, a compiler that defines __GNUC__ but not
// __STDC__, which is what the dialect's faked __GNUC__ meets in clang's MS mode (it leaves __STDC__ out, as
// MSVC does); 2.39 has no such check. <sys/cdefs.h> is read once here with __STDC__ given, and the macro is
// taken away again so every other header still sees MSVC's dialect.
#ifndef __STDC__
#define __STDC__ 1
#include <features.h>
#undef __STDC__
#endif

#endif
