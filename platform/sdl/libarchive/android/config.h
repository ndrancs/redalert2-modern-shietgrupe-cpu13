/* SPDX-License-Identifier: BSD-2-Clause */
/* libarchive's configuration for the Android build (lane A1): the Linux build's (bionic has what glibc gives the
   reader), with the differences below. */
#include "../linux/config.h"

/* bionic's nl_langinfo / langinfo.h are only available from API 26; the game
   targets android-24, and archive_string.c already falls back to "UTF-8" on
   __BIONIC__ when HAVE_NL_LANGINFO is not set. */
#undef HAVE_LANGINFO_H
#undef HAVE_NL_LANGINFO