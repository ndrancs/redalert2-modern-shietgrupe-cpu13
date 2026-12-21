# Class-D dependency notes (the hand items)

Recorded while working down `docs/class-d-ranking.md`. A family is only integrated
when its prerequisite state exists; until then it stays `mapped`.

## aircraft.cpp Do_MISSION_ATTACK (35 hooks)
- Integrated: `CurleyShuffle` (4 hooks) - one fixup replaces the four
  `Rule->IsCurleyShuffle` reads.
- Needs `AircraftExt::GetLandingDir` (and `ExtendedAircraftMissions`) for the
  `PoseDir1/2` hooks; needs the firing-sequence dispatcher for the strafe/burst
  hooks; `ScatterCell` needs the scatter math.

## techno.cpp Fire_At (28 hooks)
- Integrated: `ChargeTurret.Delays` (2 anchors).
- The rest (burst fix, turret recoil, toggle laser weapon index, fire-once,
  obstacle cell set/unset, spark target) need the Phobos firing-sequence
  dispatcher `Ext/Techno/Hooks.Firing.cpp` and its host state.

## building.cpp Exit_Object (18 hooks)
- `KickOutUnit_*Type_Phobos` (4 hooks) only clear `HouseExt` factory pointers.
  Those pointers are set by the parallel-AI production feature
  (`BuildingClass_Update_Factory_Phobos` 0x4502F4, `AllowParallelAIQueues` and
  `ForbidParallelAIQueues_*`). That feature must be ported first, or the four
  clears are no-ops.
- `PoseDir1/2` need `AircraftExt::GetLandingDir`.
- `CloningVats`/`CloningFacility` need the engine cloning state, the production
  anim needs the anim type, the placement hooks need building placement.

## bullet.cpp AI / Detonate (18 + 17 hooks)
- Integrated: the ApplyGravity family (7 sites: `Barrel_Pitch`, `Fire_At`,
  `In_Weapon_Range`, the missile mission's speed and two pitch calls,
  `BulletClass::AI`) through `YR_Ext_Bullet_Gravity`, plus
  `MissileSafetyAltitude` through `YR_Ext_Bullet_Safety_Altitude`. The
  `WeaponTypeClass` speed/get-speed and `Allowed_Threats` (`AAOnly`) hooks are
  the same bridge.
- Blocked on the unreconstructed `MapClass::DamageArea` body and
  `WarheadTypeClass::Detonate` (the STOP list). The BulletType model already
  carries the data (`yr_bullet.hpp`).

## What unblocks the most
1. The parallel-AI production feature (House factory pointers) -> 4+
   Exit_Object hooks and the House production families.
2. The firing-sequence dispatcher -> most of Fire_At's 26 remaining hooks.
3. `MapClass::DamageArea` / `WarheadTypeClass::Detonate` -> ~35 bullet and
   many warhead hooks (STOP items for the owner).
