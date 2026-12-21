# Trajectory integration (batch B4, first cut)

Status: the Phobos `Straight` trajectory is wired into the engine's bullet path on
`agent/trajectory-engine`. This document says exactly what is wired, what is not,
the risks, and the test evidence. **Gameplay is not validated**: only a device run
can prove it.

Pin: Phobos `6878a4949cc54e19cf998b7b7656091779485d0f`
(`src/Ext/Bullet/Trajectories/*`), read-only in `.reference/Phobos`. Engine:
`vendor/ra2-decomp/src/bullet.cpp`.

## 1. What is wired

One trajectory kind, `Straight`, and only its core flight. The pieces:

| Piece | Where |
| --- | --- |
| Per-bullet type data (`Trajectory`, `Trajectory.Speed`, `Trajectory.Straight.DetonationDistance/LeadTimeCalculate/PassThrough`) | `yr/glue/yr_trajectory_engine.hpp` (`read_trajectory_type`), cached per `BulletTypeClass *` in `port/src/yr_ext_host.cpp` (`yr_ext_cache_bullet_type`) |
| Per-bullet state (target, last target, remaining distance, lead-pending) | `yr_ext::TrajectoryState`, held in the host's `ExtMap<void *, TrajectoryState>` keyed by the `BulletClass` pointer |
| Launch aiming | `trajectory_launch`: velocity = source->target normalized to `Trajectory.Speed`; `RemainingDistance = distance + speed` (Phobos `OnUnlimbo`/`PrepareForOpenFire`) |
| One-shot target lead | `trajectory_update`: on the first update, target velocity = current - target-at-Unlimbo, the meet point from `solve_intercept` (`yr_trajectory_core.hpp`), velocity re-aimed, `TargetCoords` rewritten (Phobos `BulletPrepareCheck`) |
| Per-frame flight | `trajectory_update` adds this frame's gravity back into the velocity (the engine's `Ballistic_Move` subtracts it, so the path stays straight -- Phobos `OnAIVelocity`), decrements the remaining distance, and detonates on `RemainingDistance < 0` or distance to the aim point `< DetonationDistance` (Phobos `BulletDetonatePreCheck`) |
| Engine seams | `yr/fixups.json` rows below |

The engine-side wrappers live in `yr/glue/yr_ext_engine.cpp`
(`YR_Ext_Bullet_*`); the host side in `port/src/yr_ext_host.cpp`; the C bridge
declarations in `port/include/ra2port/yr_ext_host.h`.

### Engine anchors (`vendor/ra2-decomp/src/bullet.cpp` at this pin)

| Anchor | Line | Seam |
| --- | --- | --- |
| `BulletClass::~BulletClass` | 168 | `YR_Ext_Bullet_Destroy(this)` first: the side-table entry is erased with the object |
| `BulletClass::AI`, after `coord = PositionCoord;` | 354 | declares `yr_traj_detonate` and calls `YR_Ext_Bullet_AI(this)` once, before the movement branches |
| `BulletClass::AI`, `switch (impact)` | 562 | `if (yr_traj_detonate) forced = true;` forces the engine's own detonation path |
| `BulletClass::Unlimbo`, before `Fuse.Arm_Fuse` | 784 | `YR_Ext_Bullet_Unlimbo(this)`: creates the state and aims the launch velocity; the fuse keeps arming |
| `BulletClass::Load`, before `new (this) BulletClass(NoInitClass())` | 1247 | `YR_Ext_Bullet_Load_Begin(this)`: erase before the in-place reconstruction |
| `BulletClass::Load`, after `Swizzle_Pointer(&NextAnim)` | 1257 | `YR_Ext_Bullet_Load_End(this)`: re-create from the saved `Class`, `TargetCoords`, `PositionCoord` |

No member is added to `BulletClass`, `BulletTypeClass`, `WeaponTypeClass` or
`WarheadTypeClass`; their sizes, field order and save format are unchanged. The
type data is cached outside the engine type objects, like the warhead Versus table.

### Vanilla path when the extension is off or the bullet has no trajectory

Every seam calls the host, and the host returns immediately unless it holds state
for that bullet pointer:

- `yr_ext_cache_bullet_type` does nothing when the rules source is gone (which it
  is when the layer is off: `yr_ext_load_rules` returns before making one).
- `yr_ext_bullet_unlimbo` does nothing when the type has no cached `Trajectory=`.
- `yr_ext_bullet_ai` does nothing when the bullet pointer has no state (it never
  touches the out parameters then).
- `yr_ext_bullet_load_begin/end` and `yr_ext_bullet_destroy` erase an entry that
  is not there.

Additionally, a bullet only takes a trajectory when `Class->ROT == 0` and
`!Class->Vertical` (checked in `yr_ext_engine.cpp`): homing missiles and vertical
shells keep the engine's own movement in this first cut.

### Persistence

No trajectory state is in the save stream. On load the engine reconstructs the
bullet from its saved fields and the host restarts the guidance deterministically
(`trajectory_restore`: target = saved `TargetCoords`, remaining distance =
distance + speed, no pending lead). This is option 1 of the audit's section 5.2.
`yr_ext_save_begin` clears the per-bullet table with the techno tables.

## 2. What is NOT wired

From `StraightTrajectory.cpp`, deliberately left out of the first cut (the fields
are not parsed and have no effect):

- `OffsetCoord`, `MirrorCoord`, `RotateCoord`, `AxisOfRotation`,
  `UseDisperseBurst` (burst offset/rotation), `ApplyRangeModifiers`.
- `TargetSnapDistance` (snap to target just before detonation), `PassDetonate*`,
  `ProximityImpact/Warhead/Damage/Radius/Direct/Medial/Allies/Flight`,
  `ThroughVehicles`, `ThroughBuilding`, `SubjectToGround`, `ConfineAtHeight`,
  `EdgeAttenuation`, `CountAttenuation` (warhead/damage hooks).
- Obstacle/through-cell checks, off-map detonation, wall/bridge checks. The
  engine's own collision checks still run for trajectory bullets (they are not
  skipped as Phobos skips them), so a bullet can still detonate on the target
  cell, a bridge or the ground through the vanilla path.
- `Bombard` and `Parabola` trajectories: a `Trajectory=Bombard/Parabola` type is
  left disabled and runs vanilla.
- Laser trails, anims, proximity warheads, `ExtraCheck` targets, save/load
  continuation of guidance state.

`yr_trajectory_core.hpp` already models more than this first cut uses (parabola
launch solutions, `advance`, bombard, early detonation); the integration uses
`solve_intercept` and the vector math, and keeps the engine's own ballistic move
instead of replacing it with `advance` (replacing it would drop the engine's
bridge, ground and obstacle handling).

## 3. Risks

1. **Gravity compensation assumes the ballistic branch.** It is only correct for
   `ROT == 0`, non-vertical bullets (enforced) whose move is
   `Ballistic_Move(position, velocity, gravity, ...)`. If a bullet type is
   `IsFloater`, the wrapper passes `Get_Floater_Gravity()`, the same value the AI
   uses.
2. **The engine's fuse and collision still fire.** For homing/fueled bullets we
   skip the trajectory anyway; for plain bullets the fuse is not checked, but
   `Is_Forced_To_Explode` (cliffs, walls, HeightAGL, AA range) and the target-cell
   collision can detonate before the trajectory's own decision. That is safer
   than Phobos's skipping, not identical to it.
3. **Speed below 8.** The engine's ballistic branch detonates a bullet whose
   speed is below 8 immediately; Phobos has a special low-speed path. A
   `Trajectory.Speed` under 8 therefore detonates on the first update.
4. **Leading is one-shot and approximate.** The target's velocity is estimated
   from one frame of position change (Phobos waits one frame and truncates to
   integer frames with a +1/+2 fudge; `solve_intercept` uses the exact quadratic).
5. **Load order.** `Load_End` needs the bullet type cache, which is filled by the
   rules load. In a normal game the rules are loaded long before a save, so this
   holds; if a bullet is loaded without its type cached, it keeps vanilla
   behaviour (no state is created).
   `PositionCoord`/`TargetCoords` are read after the engine's swizzles, as the
   save restores them.
6. **Shared file.** `yr/fixups.json` is shared with the other waves: the rows are
   appended at the end and touch only `src/bullet.cpp` anchors that no other row
   edits.

## 4. Test evidence

Host tests (Windows, MSYS2 g++ 14.2.0):

```
g++ -std=c++17 -Wall -Wextra -o %TEMP%\yr_trajectory_test.exe tests\yr_trajectory_test.cpp
%TEMP%\yr_trajectory_test.exe
trajectory: all checks passed
```

```
g++ -std=c++17 -Wall -Wextra -I port/include -I yr/glue -o %TEMP%\yr_ext_host_test.exe tests\yr_ext_host_test.cpp port\src\yr_ext_host.cpp
%TEMP%\yr_ext_host_test.exe
yr ext host: all checks passed
%TEMP%\yr_ext_host_test.exe off
yr ext host (off): inert as expected
```

The new checks cover: parsing and clamping the type data; launch direction and
speed in 2D and 3D; the remaining-distance fuse; the arrival distance; the
gravity compensation not accumulating; the exact one-shot lead meet point
(137.5 for a target moving 10/frame at speed 50); no re-aim on later frames; a
restore after load; and, through the C bridge, no-op for a type without a
trajectory, erase on detonation, erase before load, re-create after load, erase
on destroy.

Unit generation and the Android unit build:

```
python -B yr/tools/yr_units.py --out build/gen-check
yr_units: 662 headers, 435 units (3 left out) -> build/gen-check
```

(every fixup row matched; the generated `build/gen-check/units/bullet.cpp` has all
five `YR_Ext_Bullet` seams).

Configured the worktree for the local NDK build (the task's command plus the YR
option, and `RA2_LLVM_MINGW` because the RA2 half of the configure needs the
llvm-mingw headers under `E:\RA2DEC\toolchains`):

```
cmake -S . -B build/local -G Ninja ^
  -DCMAKE_TOOLCHAIN_FILE=E:\Android\Sdk\ndk\27.2.12479018\build\cmake\android.toolchain.cmake ^
  -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-24 ^
  -DRA2_SDL_SOURCE=E:\RA2DEC\toolchains\SDL3 -DRA2_NATIVE_YR=ON
```

Then:

```
ninja -C build/local CMakeFiles/yr_units_objs.dir/gen-yr/units/bullet.cpp.o \
                      CMakeFiles/yr_units_objs.dir/yr/glue/yr_ext_engine.cpp.o \
                      CMakeFiles/ra2_port.dir/port/src/yr_ext_host.cpp.o
```

exit 0: the generated `bullet.cpp` unit, the bridge unit and the host side all
compile with the NDK clang 18 (arm64-v8a, android-24).

Not done: a device run. The behaviour in a real skirmish (a `Trajectory=Straight`
bullet type, leading on/off, arrival) is unproven until it is played.

## 5. Integration requirements for the lead

- Merge the six `src/bullet.cpp` rows in `yr/fixups.json` with the rest of the
  wave's rows; they are appended at the end and do not overlap existing anchors.
- The new files are `yr/glue/yr_trajectory_engine.hpp`, the additions to
  `port/src/yr_ext_host.cpp`, `port/include/ra2port/yr_ext_host.h` and
  `yr/glue/yr_ext_engine.cpp`. No CMake change: glue `.cpp` files are globbed and
  the header is included through the existing `yr/glue` include directory.
- A mod enables it with `[120MM] Trajectory=Straight`, optional
  `Trajectory.Speed`, `Trajectory.Straight.DetonationDistance`,
  `Trajectory.Straight.LeadTimeCalculate`, `Trajectory.Straight.PassThrough`.
- `RA2_NATIVE_EXTENSIONS=on` (or `ext_configure(true, ...)`) is still required:
  the type data is only cached when the layer is on.
- Do not claim gameplay validation until a device run.
