RA2 (preview)
=============

RA2 is a native port of Red Alert 2 and Yuri's Revenge for the Mac (Apple silicon), Windows (64-bit), Linux
(x86_64), iPhone/iPad and Android (arm64), built from the games' decompiled and rebuilt source. This is a PREVIEW:
see "Known issues" below.

  RA2 is an unofficial, fan-made port. It is not affiliated with, endorsed by, or sponsored by Electronic Arts Inc.
  "Command & Conquer" and "Red Alert" are trademarks of Electronic Arts Inc.

  No game data is included: RA2 contains no game files, art, audio, video, maps or text from the games. To play you
  need your own legally obtained copy of Red Alert 2 (Yuri's Revenge is optional): the retail release patched to
  version 1.006, or the Steam / EA app "Command & Conquer: The Ultimate Collection" version. RA2 reads the files
  from your installation and never changes them.

  RA2 is free software under the GNU General Public License, version 3 or later. The licences, the third-party
  notices (THIRD_PARTY.md) and the exact source commits (SOURCE.txt) are in the "licenses" folder that comes with
  every download. Source code: https://github.com/meastes/redalert2-modern

On Linux, unpack the tarball and run:
  RA2/ra2yr-native --data-dir "<your Red Alert 2 folder>"
It opens Red Alert 2; Yuri's Revenge is in the same program's main menu (the switch above the buttons), or start it
directly with --game=yr; --launcher shows the game picker (Red Alert 2 or Yuri's Revenge) first. It needs a 64-bit x86
Linux with glibc 2.35 or later; SDL3 is bundled in the folder (libSDL3.so.0), so no packages are needed.
Yuri's Revenge reads Red Alert 2's files from the same folder, so both games install into one folder. Run
RA2/install-desktop.sh once to add a menu entry: it writes ~/.local/share/applications/ra2.desktop and the icon for
wherever this folder is unpacked (run it again if the folder moves; --uninstall removes them). A menu launch asks for
the game folder the first time. Keep ra2yr-native beside its two engine files and libSDL3.so.0.

On Android, open RA2-android-arm64.apk on the phone or tablet (Android 9 or later, 64-bit ARM) and allow the install.
The Android version is maintained by contributors and has had little testing: a few skirmishes on one phone, and an
emulator. The maintainer has not run it.

The player guide follows.

