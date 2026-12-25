# Credits & Attribution

**RA2 Modern — Android** is an unofficial, open-source community port released under the **GNU General Public License v3.0 or later** (`LICENSE`). No original game files, executables, assets, or trademarks are included; players provide their own legally owned copy of the game.

## Android Fork, Mobile UX & Mod Compatibility

- **shietgrupe-cpu13** — [github.com/shietgrupe-cpu13/redalert2-modern](https://github.com/shietgrupe-cpu13/redalert2-modern)
  - Android launcher UI, mobile touch controls & customizable command rail, and diagnostics exporter
  - Generic Ares & Phobos mod compatibility layers (custom foundations, multi-bag audio, custom missiles, cloaking & AttachEffect, two-pass custom ArmorTypes, fast cached INI loading, mod menu theming, crash hardening)
  - Automated Android ARM64 CI builds and release packaging

## Upstream Native Engine Port

- **meastes** — [github.com/meastes/redalert2-modern](https://github.com/meastes/redalert2-modern)
  - Native ARM64 / x86_64 C++ engine port and combined Red Alert 2 + Yuri's Revenge host
  - SDL3 platform layer, Win32 / DirectDraw / DirectSound / Winsock compatibility seams
  - Phobos extension host layer, save compatibility, and automated regression harness

## Engine Decompilation & Reconstruction

- **gibbo101/ra2-decomp** — [github.com/gibbo101/ra2-decomp](https://github.com/gibbo101/ra2-decomp)
  - Matching decompilation of *Yuri's Revenge* (`vendor/ra2-decomp`)
- **mischa85/RedAlert2** — [github.com/mischa85/RedAlert2](https://github.com/mischa85/RedAlert2)
  - Matching decompilation of *Red Alert 2* 1.006 (`vendor/ra2-rebuild`)
- **OpenTS-Developers/TibSun** — [github.com/OpenTS-Developers/TibSun](https://github.com/OpenTS-Developers/TibSun)
  - *Tiberian Sun* GPL reconstruction headers (`vendor/tibsun`)
- **electronicarts/CnC_Renegade**
  - Westwood Online API headers (GPL release)

## Modding Extensions & Clean-Room References

- **Phobos Developers** — [github.com/Phobos-developers/Phobos](https://github.com/Phobos-developers/Phobos)
  - *Yuri's Revenge* engine extension reference and design baseline
- **Ares Developers** — [github.com/Ares-Developers/Ares](https://github.com/Ares-Developers/Ares)
  - *Yuri's Revenge* Ares extension specification
- **VERA20K clean-room Ares documentation**
  - Independent behavioral documentation used for clean-room reimplementations

## Libraries, Fonts & Artwork

| Component | License | Role |
| --- | --- | --- |
| **SDL3** 3.4.2 | zlib | Windowing, touch/input, audio, and GPU rendering |
| **libarchive** 3.8.11 | BSD-2-Clause | `.rar` archive reading for mod import |
| **zlib** 1.4 | zlib | `.zip` extraction and decompression |
| **Oxanium** | SIL OFL 1.1 | Launcher display typeface |
| **IBM Plex Sans & Mono** | SIL OFL 1.1 | Launcher body & monospace typefaces |
| **stb_truetype** 1.28 | Public Domain / MIT | Font rasterization |
| **Android App Icon** (`packaging/icon/ra2-android-logo.png`) | Original AI-generated artwork | Tactical emblem containing no EA or Westwood assets or trademarks |

## License & Legal Notice

- Licensed under **GNU GPL v3.0 or later** (`LICENSE`).
- Engine source files carrying an Electronic Arts copyright notice are additionally governed by **EA's GPL Section 7 terms** (`vendor/ra2-rebuild/LICENSE.md`, `vendor/ra2-decomp/COPYING.md`, `vendor/tibsun/LICENSE.md`), which grant no rights to Electronic Arts trademarks.
- See `THIRD_PARTY.md` for complete pinned commit digests and dependency provenance.
