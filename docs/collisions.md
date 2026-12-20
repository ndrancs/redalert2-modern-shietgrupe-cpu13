# Batched Phobos / Ares fixup collisions

This file records the collision found in `wave/class-d-house-tech-tree` before
the wave can merge into `android-port`. The pinned Ares tree remains external;
no Ares source or fixups are copied here.

| Phobos behaviour | Phobos engine line | Ares row | Collision | Candidate handling |
| --- | --- | ---: | --- | --- |
| `FactoryPlant.AllowTypes`, `DisallowTypes`, and per-type `FactoryPlant.Multiplier` at `TechnoTypeClass::Cost_Of` | `src/techtype.cpp`: `return(Raw_Cost() * b * a);` | 7176 | Ares replaces the surrounding `float b` / return block to call `ares::build_cost_mult(this, b)`. The Phobos return-line fixup therefore matches zero after Ares rows are applied, so the `ares-phobos` configure lane fails. | Route both behaviours through one shared cost seam, after verifying the exact Ares multiplier contract; or keep Ares's multiplier and mask the Phobos restricted-plant behaviour in combined builds. |

The refund fixup is a separate line from Ares row 7178 and passes the generated
unit transformation. It is held with the cost row because the behaviour must
remain consistent between cost and refund.

Preflight still reports the existing 20 Ares rows owned by 15 shared seams;
the new `Cost_Of` collision is not yet represented in `yr/ext_overlap.json`.
