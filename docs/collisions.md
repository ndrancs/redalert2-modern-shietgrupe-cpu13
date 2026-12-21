# Batched Phobos / Ares fixup collisions

The pinned Ares tree remains external; no Ares source or fixups are copied
into this repository. The FactoryPlant cost overlap is owned by one local
shared seam and filtered from Ares's generated units.

| Phobos behaviour | Engine source | Ares rows | Resolution |
| --- | --- | ---: | --- |
| `FactoryPlant.AllowTypes`, `DisallowTypes`, `MaxCount`, and per-product `FactoryPlant.Multiplier` | `src/techtype.cpp`, `TechnoTypeClass::Cost_Of` and `GetRefund` | 1192, 1193 | `YR_Ext_Factory_Plant_Cost_Multiplier` calls the pinned Ares `build_cost_mult(type, multiplier)` first, then multiplies the Phobos restricted-plant factor. `yr/ext_overlap.json` assigns both Ares rows to this seam, so generated Ares+Phobos units have exactly one owner for each multiplier. |
| Sonic wave table bounds and `Wave.Color` | `src/wave.cpp`, `WaveClass::Set_Sonic_Pixel` | 328, 1010 | `YR_Ext_Wave_Sonic_Tint` owns the source block. It bounds the radius-table lookup by the pinned 300 by 300 array extent, clamps sonic amplitude to 12 before the 14-entry lookup, then calls the exact pinned Ares `wave_tint(color, intensity, dest)` helper when enabled. |
| FactoryOwners permanent plans and Ares Prism capture callback | `src/building.cpp`, `BuildingClass::Captured` | 492 | Both edits extend the same `if (newowner != House)` block. Local fixup row appends its callback after the opening brace; the external Ares row still matches that unchanged prefix and appends `ares::prism_captured` after it. `yr_units.py` applies local rows then external rows; we verify both rows match exactly in the combined generation check. No Ares code is copied and neither behavior displaces the other. |

The refund seam runs before the `Soylent` return, matching Ares's source
ordering. The Phobos restricted factor is applied only on the normal refund
calculation, matching Phobos's hook location. Exact signatures are taken from
pinned `ares_hooks.h` and reconstructed engine source; no Ares code is copied
into the port.
