# Push report - 9eae99a

Per-push report from the bulk-converter plan. Later reports live beside this one
(`docs/reports/<sha>.md`); the pending push 7028c99 is noted at the end.

## Census (docs/census.md, 2,099 Phobos hook sites)

| class | sites | remaining | integrated | host_tested |
|---|---:|---:|---:|---:|
| A INI/rules parsing | 47 | 47 | 0 | 0 |
| B ext create/destroy/save/load | 132 | 131 | 0 | 1 |
| C function-entry/return | 223 | 167 | 0 | 0 |
| D mid-function | 1,374 | 1,359 | 6 | 5 |
| E needs a missing engine function (STOP) | 21 | 21 | 0 | 0 |
| F UI/render/platform | 302 | 302 | 0 | 0 |

Nothing is gameplay_validated: the device campaign (P5) is the only qualifier.

## Generators

| tool | class | sites | emitted | anchored / proposed | masked | Ares collisions |
|---|---|---:|---:|---:|---:|---:|
| tools/ini_converter.py | A | 47 | 497 INI reads | 26 / 26 | 124 | 0 |
| tools/ext_lifecycle_converter.py | B | 132 | lifecycle ops | 66 / 1 | 238 | 0 |
| tools/function_hooks_converter.py | C | 223 | jump/patch macros | 24 | 296 | 0 |
| tools/phobos_census.py | all | 2,099 | - | - | - | - |
| tools/class_d_ranking.py | D | 1,374 | 526 engine functions | 119 unmapped | - | - |

A masked input is never guessed; the reason is in the generated report
(`yr/generated/*.md`).

## Branches

- Merged and green: the wave-2 subsystem branches (their pure models and tests).
- Merged in this push: the class-D ranking, AircraftType CurleyShuffle and
  ChargeTurret.Delays seams.
- Red in this cycle: none outstanding (earlier red runs 50265700403,
  50267286363, 50268302528, 50269983820 were each fixed: section-prefixed INI
  keys, the interpolation erase, the ccache config path, and the AI action
  range).

## Preflight and CI

- Local before the push: `preflight --python` ok, `preflight --host` ok (the
  POSIX-only tests skipped on Windows), NDK object compiles of the affected
  generated units ok.
- android-port run `50306777689`: all four jobs green (arm64, combined,
  ares-phobos, apk).

## Open STOPs and collisions

- STOP-class engine functions still missing: `MapClass::DamageArea`,
  `WarheadTypeClass::Detonate`, `ObjectClass::Health`, `Select_Weapon` /
  `Get_Weapon` (21 class-E sites).
- Ares collisions waiting on an owner decision: `Can_Fire` row 671,
  `TeamClass::AI` row 614, UI 0x6A99F3 / 0x6A9316 / 0x6D4684 / 0x6D4B25.
- YRpp shim blocked: the pinned checkout's YRpp submodule is empty (survey:
  149 includes, 11 exact, 55 mappable, 83 real shim headers).

## Pending

`7028c99` (parallel-AI factory tracking) plus the converter proposal upgrades
`f700560` and `c2eb4fd` are in run `50309925041`, not yet reported.
