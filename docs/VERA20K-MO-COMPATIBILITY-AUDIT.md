# VERA20K / Mental Omega compatibility gap (2026-12-22)

## Scope and evidence

This compares VERA20K's public compatibility documentation with the current
RA2Modern implementation and the user-provided Mental Omega 3.3.6 INI tree.
It does not claim a runtime test of Mental Omega in either engine. The Android
APK installed on the test phone is still the Phobos-only B12 profile.

VERA describes its Ares support as partial and Rust-native, not as loading the
Ares DLL. Its documented Ares feature inventory includes startup INI behavior,
generic prerequisites, FactoryOwners, spy effects, combat systems, menus and
many other subsystems. It explicitly warns that loading a mod does not mean all
of its Ares features are supported. See
[VERA20K Ares compatibility](https://github.com/YuriPlanet/vera20k/blob/main/docs/en/ares.md)
and [VERA20K modding](https://github.com/YuriPlanet/vera20k/blob/main/docs/en/modding.md).
Mental Omega's own install guide says MO 3.3 requires Yuri's Revenge 1.001 and
ships the Ares DLL: [official install guide](https://www.mentalomega.com/index.php?page=install).

## Comparison

| Area | VERA20K documented behavior | RA2Modern now |
| --- | --- | --- |
| Engine path | Separate Rust reimplementation with built-in extension readers and runtime | Preserves the reconstructed C++ engine and Android host |
| Ares code | Partial Rust-native implementation; its documentation says some behavior is translated from Ares source and includes Ares copyright/license notices | The public APK is Phobos-only. Clean-room work adds prerequisite list/negative/theater and stolen-tech behavior behind the engine bridge; no complete Ares runtime is in this APK |
| Mod startup | Selects Ares reading before archives/INIs based on settings, mod declarations, `ares.mix`, and recognized rules keys; documents Ares INI syntax and includes | Discovers and selects isolated mod profiles and applies resource/config inputs; missing extension requirements are now warnings so a mod can be launched for testing. This does not supply the missing Ares reader/runtime behavior |
| Phobos | Broad ported subset, individually listed with limitations | Several Phobos subsystems are integrated or host-tested, but the completion matrix still contains a large remaining set and 0 gameplay-validated hooks |
| Mental Omega | User reports MO playable; public VERA docs still warn that large conversions can use unsupported extension keys | Not verified. The user-provided MO INIs contain repeated FactoryOwners and StolenTechs entries; support of one prerequisite path cannot establish gameplay compatibility |

The user-provided MO tree has 52 `FactoryOwners` references and 34
`Prerequisite.StolenTechs` references across its INI files. Many StolenTechs
entries may disable the requirement with `-1`; the count is a search signal,
not a count of active gameplay requirements. Factory owner restrictions and
their source-country/plan persistence remain a clear gap.

## Implementation direction

1. Keep the Ares requirement visible in the mod card and startup summary, but
   allow explicit launch for compatibility testing. The current working tree
   changes this path; a warning bypass is not a compatibility claim.
2. Implement the FactoryOwners subsystem as one coherent unit: parse and
   validate country lists, track initial factory owner and acquired plans in
   host-side registries, handle capture/loss/permanent plan rules, save/load
   extension state, and enforce production checks. Keep all engine class
   layouts unchanged.
3. Build tests around ownership transitions, forbidden owners, permanent plans,
   neutral/preplaced factories, and save/load before wiring exact native seams.
4. Continue with MO-used Phobos/Ares-compatible systems by subsystem. Keep
   archive loading, rules loading, menu startup, skirmish startup, gameplay,
   and save/load evidence separate.

## Provenance and licensing

Use VERA20K's public documentation, architecture and test organization as
research input only. Do not copy or line-translate its Ares implementation.
VERA's own Ares page states that some of its implementation is translated from
Ares source and carries Ares copyright/license notices, so its source is not a
clean provenance shortcut for RA2Modern. Continue using Ares behavior
documentation and independently written code; keep unresolved Ares-derived
source out of a public APK and record provenance per subsystem.

## Status

- Installed test APK: Phobos-only B12, not the current `android-port` commit.
- The Ares launch gate is being changed to an advisory warning in the current
  uncommitted batch; it requires Android CI and install validation.
- `Prerequisite.Lists`, `Negative`, `RequiredTheaters`, and `StolenTechs` have
  host regression coverage. No Mental Omega gameplay validation has been done.
- FactoryOwners now has a clean-room host policy and C bridge, exact pinned YR
  constructor/capture/`Can_Build` fixups, side-table provenance and plan state,
  and versioned save/load fields. Host regression tests cover ownership lists,
  capture, plans, AI behavior and save/load. Native unit compilation and live
  mod gameplay are still outstanding, so this work is not yet runtime-integrated
  evidence and does not establish broad Ares or Mental Omega compatibility.
- Next subsystem: finish FactoryOwners runtime validation and real-mod capture/
  save-load tests, then take the next MO-used Phobos subsystem as a batch.
