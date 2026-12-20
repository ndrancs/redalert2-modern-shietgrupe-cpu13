# Batched Phobos / Ares fixup collisions

The pinned Ares tree remains external; no Ares source or fixups are copied
into this repository. The FactoryPlant cost overlap is owned by one local
shared seam and filtered from Ares's generated units.

| Phobos behaviour | Engine source | Ares rows | Resolution |
| --- | --- | ---: | --- |
| `FactoryPlant.AllowTypes`, `DisallowTypes`, `MaxCount`, and per-product `FactoryPlant.Multiplier` | `src/techtype.cpp`, `TechnoTypeClass::Cost_Of` and `GetRefund` | 1192, 1193 | `YR_Ext_Factory_Plant_Cost_Multiplier` calls the pinned Ares `build_cost_mult(type, multiplier)` first, then multiplies the Phobos restricted-plant factor. `yr/ext_overlap.json` assigns both Ares rows to this seam, so generated Ares+Phobos units have exactly one owner for each multiplier. |

The refund seam runs before the `Soylent` return, matching Ares's source
ordering. The Phobos restricted factor is applied only on the normal refund
calculation, matching Phobos's hook location. Exact signatures are taken from
the pinned `ares_hooks.h` and reconstructed engine source; no Ares code is
copied into the port.
