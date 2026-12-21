# Extension state persistence: AttachEffect and shields

Status: implemented through the host save bridge and covered by host tests,
including the Ares-compatible stolen-technology side table. The ARM64 and
combined-engine builds are the integration checks; no save/load gameplay run
has validated these extension records yet. The implementation is
`yr/glue/yr_ext_save.hpp`, with tests in `tests/yr_ext_save_test.cpp` and
`tests/yr_ext_host_test.cpp`.

Phobos is studied read-only at pin `6878a4949cc54e19cf998b7b7656091779485d0f`
(GPL-3.0, as this port): what follows is a description of its design, no code is
copied. YRpp is not used.

## 1. How Phobos persists extension state

Phobos is a DLL injected into `gamemd.exe`; its extension state lives in
`ExtMap`/`Container` side tables keyed by the game object's address, exactly as
this port's `yr_ext_host` tables do, and it rides the game's own save stream.

**The save flow** (`src/Phobos.Save.cpp`):

- `MainLoop_SaveGame` (0x55DBCD) runs right before `LogicClass::Update()` and
  decides when a save happens (`ScenarioClass::WasGameSaved`,
  `Phobos::ShouldSave`, `SaveGameOnScenarioStart`).
- `PassiveSaveGame` builds a name and calls `ScenarioClass::SaveGame`; the
  multiplayer naming hooks keep the `SVGM_XXX.NET` indices consistent with the
  XNA CnCNet client.
- `GameSave_SavegameInformation` (0x67D04E, `src/Phobos.Ext.cpp`) stamps
  Phobos's version into the save's version info, so the load dialog filters
  saves written by another Phobos version. The stream itself has no overall
  version or checksum.

**The extension blocks** (`src/Phobos.Ext.cpp`, `PhobosTypeRegistry`):

- `SaveGame_Phobos` (0x67D32C) calls `SaveGlobals` then `SaveExtensions`.
- `LoadGame_Phobos` (0x67E826) calls `LoadGlobals` then `LoadExtensions`.
- `LoadGame_PostSwizzle_Phobos` (0x67E685) relinks the extensions into their
  owners' inline slots after the swizzle manager has remapped every pointer,
  and allocates extensions for objects the game created while loading.
- `AbstractClass_Load_ClearExtensionSlot` (0x4103D0) clears the saved extension
  pointer out of an object's image right after the image is read, so nothing
  fetches a stale pointer during the load window.

**Per-container layout** (`src/Utilities/Container.h`, `SaveAllToStream` /
`LoadAllFromStream`):

1. a header block: a per-class canary and the item count;
2. per extension, a length-prefixed block holding the extension's save-time
   address, its owner's save-time address, and the serialized members.

On load each extension object is reconstructed, `old address -> new extension`
is registered with the game's `SwizzleManagerClass`, and the members are read.
Pointer members are written as raw addresses and, on load, handed to
`SwizzleManagerClass::Swizzle(&ptr)` (`Swizzle` in
`src/Utilities/Swizzle.h`): the field is nulled and a fixup is queued. The game's
object `Load` functions announce `Here_I_Am(save_time_id, this)`, and the
swizzle pass at the end of the load resolves every queued field. A pointer that
is never announced faults the pass (the original's deliberate divide by zero).

**What the AttachEffect/Shield serializers persist:**

- `TechnoExt::Serialize` (`src/Ext/Techno/Body.cpp`): the shield object, the
  vector of attached AttachEffect objects, the AE properties, the current
  shield type, and many timers (passenger deletion, charge turret, auto-death,
  delayed fire, ...).
- `AttachEffectClass::Serialize` (`src/New/Entity/AttachEffectClass.cpp`):
  duration and its override, delay/current delay/initial delay/recreation
  delay, the type pointer, the techno pointer, invoker/source/animation
  pointers, flags, and the armor-multiplier and reflect-damage timers.
- `ShieldClass::Serialize` (`src/New/Entity/ShieldClass.cpp`): the techno and
  its type, the idle animation, the self-heal and respawn timers with their
  warhead modifiers, hit points, online/cloak/temporal/attached flags, the
  shield type, warhead overrides, the last break frame and the last health
  ratio.

**Type identity** is the type *name*: `Enumerable<T>::SaveGlobals` writes each
type's old address, its name and its fields; `LoadGlobals` clears the list,
re-creates it with `FindOrAllocate(name)` and registers `old -> new` with the
swizzle manager.

**What Phobos does not persist:** anything not held by a registered extension
container or `Enumerable` (map-mode extensions such as `EBolt` are explicitly
skipped), nothing for objects whose extension was never allocated, and no
whole-stream version, length or checksum beyond the per-container canaries and
the version stamp in the save's metadata. Correctness depends on the game's
swizzle table announcing every saved pointer.

## 2. Why this port does not copy that mechanism

- This port has its own save format (`docs/MOD-PORT-ROADMAP.md`): extension
  state belongs in our own stream, not in a DLL heap image.
- The side tables are keyed by live pointers (`port/src/yr_ext_host.cpp`), and
  a pointer is not an identity across a save and a load: every object has a new
  address after a load, and a freed address can be reused by an unrelated
  object.
- There is no Syringe and no need for the game's swizzle table for our data:
  stable ids and type names make the block independent of address remapping and
  of the order the engine loads objects in.
- Phobos's canary-per-container scheme would let a partially valid stream
  apply half its records. Here the block is validated whole and applied atomically.

## 3. The stream

`yr/glue/yr_ext_save.hpp` defines it. Little-endian, field by field (no struct
images, no padding), so it is identical on every host.

```
header (20 bytes)
  0  u32  magic             0x31584559 ("YEX1")
  4  u16  container version kSaveContainerVersion = 2 (version 1 remains readable)
  6  u16  profile id        SaveProfile::id
  8  u16  profile revision  SaveProfile::revision
  10 u16  flags             reserved, must be 0
  12 u32  payload size      bytes after the header
  16 u32  checksum          CRC-32 (IEEE) of bytes [0,16) followed by the payload
payload
  u32 object count
  per object (in id order when written by snapshot):
    u64 id
    u16 owner type name length + bytes        (0 when not recorded)
    u16 effect count
      per effect (in stack order):
        u16 type name length + bytes
        i32 remaining frames                  (negative: no limit)
    u8  shield present (0 or 1)
      when 1:
        u16 type name length + bytes
        i32 current hit points
        i32 cooldown frames
  u32 house stolen-tech count (version 2 only; at most 64)
  per house (in id order):
    u64 stable house id (HeapID + 1; zero is reserved)
    u32 stolen technology bit mask (indices 0..31)
```

Version 1 ends after the object records and loads with no stolen-technology
state. Version 2 validates house ids and masks before applying them. House
technology bits remain in a host side table; no saved engine class layout is
changed.

The `SaveProfile` is the "per-profile revision": one profile is one set of
persisted state, and its revision is bumped whenever a field is added, removed
or reinterpreted. A stream carries the profile and revision it was written
with, and a load requires both to match - a stream from another layout is
rejected, never misread. Profile 1 (`kAttachEffectShieldProfile`) is this
AttachEffect + shield state, revision 1.

## 4. Stable identities

- **Object id**: a `u64` supplied by the caller (`IdOf`). It must be the same
  across a save and the load of that save, and unique among the objects that
  carry extension state. The recommended source is the engine's
  `AbstractClass::ID` via `Fetch_ID()`: it is assigned from
  `ScenarioClass::Get_Unique_ID()` at creation, is part of the saved object
  image (`AbstractClass::Save` writes the image, `AbstractClass::Load` restores
  it), and
  `ScenarioClass::UniqueID` itself is saved with the scenario image, so new
  objects after a load continue above the loaded ids. The save-time stream id
  (the 4-byte address the swizzle manager uses) is deliberately *not* used: it
  is an address, different in every run.
- **Type names**: `AttachEffectType::name` / `ShieldType::name`, resolved with
  `registries()`' case-insensitive lookup on load. The registries deliberately
  keep type objects across rules reloads (`yr_ext_registry.hpp`), so a name
  always resolves to one object per run, and a save from before a rules reload
  still restores.

No pointer is ever written to the stream.

## 5. Bounds, validation and the transactional load

`SaveLimits` (defaults): at most 65536 objects, 256 effects per object, 96
bytes of a type name, 64 MiB of stream, and 64 house records. Every count and length is checked
*before* it is used to reserve or loop; every read is bounds-checked against
the buffer.

`decode` rejects, with a distinct `SaveError`: a bad magic, another container
version, another profile, another revision, reserved flags, a payload over the
limit, truncation, trailing bytes, a bad checksum, too many objects or effects,
an over-long name, a repeated id, an empty type name, a shield flag other than
0/1, and negative shield values. It builds its result separately and assigns
it only on success, so a failed decode leaves the caller's state untouched.

`apply` resolves every record first - object by id, effect and shield types by
name, the effect stack rebuilt through `AttachEffectList::attach` and verified
entry by entry (type and remaining frames) - and only then writes the tables.
Any failure returns before the first write. Rebuilding by replay matters: the
model enforces stacking caps and groups, so a saved stack that the current
rules would no longer produce is reported as `effects_not_restorable` instead
of silently becoming a different stack. (A reachable stack always replays
exactly: `attach(type, remaining)` stores `remaining` as given for every value
the live list can hold.)

`load` = `decode` + `apply`.

## 6. What is persisted, what is not

Persisted, per techno with state:

- each attached effect: type name, remaining frames, and its position in the
  stack (the order of the list);
- its shield, if any: type name, current points, cooldown frames (the respawn
  timer);
- optionally the techno's own type name, when the caller supplies
  `TypeNameOf` (a load with `LiveTypeNameOf` then refuses a record whose live
  object has a different type - a guard against an id collision).

Also persisted outside the engine class layouts:

- each house's Ares-documented stolen-technology bit mask, keyed by the
  engine's stable `HeapID + 1` house id. Container version 2 adds this section;
  version 1 saves remain readable with an empty stolen-technology table.

Not persisted, on purpose:

- the `techno_types` map: it mirrors the engine's type and is set by
  `yr_ext_techno_init` when the loaded object is created;
- the type registries: the rules INI is read again on every load;
- warhead versus tables and per-type data: derived from the rules;
- anything for objects with no extension state (nothing to restore);
- extension state of objects the stream does not name: `apply` leaves them
  alone (the scenario lifecycle is responsible for clearing them, section 9).

## 7. API

```cpp
// the live tables, by reference (never a copy)
struct SideTables { ExtMap<void*,AttachEffectList> &effects; ExtMap<void*,Shield> &shields;
                    std::map<void*, void const*> &types; };
struct SaveContext { IdOf id_of; TypeNameOf type_name_of; };   // std::function
struct LoadContext { ObjectOf object_of; LiveTypeNameOf type_name_of; };

SaveError snapshot(SideTables const&, SaveContext const&, SavedState&);   // tables -> state
SaveError encode(SavedState const&, std::vector<std::uint8_t>&, SaveProfile = ..., SaveLimits = ...);
SaveError decode(std::vector<std::uint8_t> const&, SavedState&, SaveProfile = ..., SaveLimits = ...);
LoadResult apply(SavedState const&, SideTables const&, LoadContext const&);
LoadResult load(std::vector<std::uint8_t> const&, SideTables const&, LoadContext const&,
                SaveLimits = ..., SaveProfile = ...);
```

`snapshot` emits records in id order, so the stream is deterministic whatever
the hash layout of the tables. It fails on a repeated id (two objects that
cannot be told apart by a load).

## 8. Tests

`tests/yr_ext_save_test.cpp` (g++, CI):

- round trip: two objects, a 3-entry stack (two capped entries and an
  unlimited one), a shield with points and cooldown, restored on *different*
  addresses;
- deterministic output from tables built in a different order;
- the empty state;
- unknown effect type and unknown shield type;
- truncated streams (empty, short header, short payload), bad magic, other
  container version, other profile, other revision, reserved flags, oversized
  payload, checksum corruption, trailing bytes;
- duplicate ids: in the stream, and two ids that resolve to one live object;
  snapshot refusing two objects with one id;
- huge declared counts and lengths (objects, effects, name) rejected by the
  limits before use;
- a failed load of each kind leaves the tables exactly as they were;
- a changed stacking cap makes the saved stack unrestorable (reported, not
  applied);
- the owner type check (match, case-insensitive match, mismatch, no check
  without the callback);
- name length exactly at the limit works, one past it is refused;
- values the model cannot hold (empty type name, negative shield points) are
  refused by the writer.

Run:

```
g++ -std=c++17 -Wall -Wextra -o yr_ext_save_test tests/yr_ext_save_test.cpp && ./yr_ext_save_test
g++ -std=c++17 -g -fsanitize=address,undefined -fno-omit-frame-pointer \
    -o yr_ext_save_test_san tests/yr_ext_save_test.cpp && ./yr_ext_save_test_san
```

Both pass (see the commit message for the exact output). Host tests exercise
the stream, not the game: this is not gameplay validation.

## 9. Engine integration requirements

Nothing below is implemented in this branch. The integration is one save block
at the scenario level, not per-object fields.

### 9.1 The block in the save stream

Both ends are in `vendor/ra2-decomp/src/saveload.cpp`, inside the compressed
`CONTENTS` stream, after all of the engine's own data - the same place Phobos
and Ares append theirs, so an unmodified reader stops before it and an
unmodified save simply has no block.

1. **Save** - `Put_All` (0x0067D300), at the end, before `return(true);`
   (line 669 at this pin): write `u32 length` then the `length` bytes of the
   stream from `encode`. Skip everything when the extension layer is off. A
   failed `snapshot`/`encode` (a duplicate id, an over-limit name) logs the
   `SaveError` and writes length 0: the save itself must not fail.
2. **Load** - `Get_All` (0x0067E440), at the end, before
   `Map.Flag_To_Redraw` (`return(true);`, line 1101): read `u32 length`. A
   read failure (end of stream) or 0 means "no extension block" (a vanilla or
   extension-off save): keep the state the engine rebuilt and return.
   Otherwise read exactly `length` bytes (bounded by `SaveLimits::max_stream`,
   rejecting a larger declared length before allocating), then `load`.

The length prefix is what makes the block optional and skippable; the stream's
own header (magic, versions, checksum) then rejects anything foreign.

**Why not `TechnoClass::Save`/`Load` per object?** `TechnoClass::Save`
(0x0070C250) writes only the object image, and `TechnoClass::Load`
(0x0070BF50) reads it and swizzles its pointers; there is no room for
extension fields there, which is exactly why the state lives in side tables.
Writing one block per object would also interleave extension data with engine
data, make the stream depend on the object order, and give no place for an
atomic whole-stream validation. One block after everything is one fixup at each
end. (If a future profile needs per-object data that must be restored *during*
object load, it can add a second profile - the format is versioned - but the
default stays whole-scenario.)

### 9.2 Lifecycle calls

- **Load begin** - in `Get_All` right after `Clear_Scenario()` (line 737):
  clear the per-object tables (`techno_effects`, `techno_shields`,
  `techno_types`) but **not** the type registries. `Clear_Scenario` destroys
  the previous scenario's objects; the clear guarantees no entry survives a
  destructor path that missed `yr_ext_techno_destroy`.
- **During object load** - `yr_ext_techno_init` runs for every re-created
  techno with its type's default effects/shield, as today. This is desired: a
  save with no extension block, or a block that fails, leaves the game in the
  state the engine rebuilt.
- **Load end** - the block is applied after every object exists and its image
  (and `ID`) is restored. The block does not need the swizzle pass (it stores no
  pointers), so it can run at the end of `Get_All`; do not move it after
  `Post_Load_Game`, which creates and destroys objects.
- **On a failed load** - log the `SaveError` and continue with the rebuilt
  state; the tables are unchanged by construction. (Fail-hard is possible by
  returning false from `Get_All`, but a rejected block leaves a consistent
  game and loses only extension state - recommend fail-soft with an error log.)
- **Scenario end / new game / mod switch** - clear the per-object tables
  (`ra2port::ext_reset()` clears them with the registries; a load-begin clear
  should not reset registries, since the rules are reloaded during the same
  load). Every destroyed object's `yr_ext_techno_destroy` already erases its
  entries on the normal path.

### 9.3 The adapter

The tables are private to `port/src/yr_ext_host.cpp`. The C bridge in
`ra2port/yr_ext_host.h` is implemented in `yr_ext_host.cpp`:

```c
typedef unsigned long long (*yr_ext_object_id_fn)(void *object, void *context);
typedef char const *(*yr_ext_object_type_fn)(void *object, void *context);
typedef int (*yr_ext_write_fn)(void *context, void const *data, int size);
typedef int (*yr_ext_read_fn)(void *context, void *data, int size);
typedef void *(*yr_ext_find_fn)(unsigned long long id, void *context);
typedef unsigned long long (*yr_ext_site_id_fn)(void *site, void *context);
typedef void *(*yr_ext_site_find_fn)(unsigned long long id, void *context);
typedef int (*yr_ext_cell_xy_fn)(void *cell, int *x, int *y, void *context);
typedef void *(*yr_ext_cell_at_fn)(int x, int y, void *context);
typedef unsigned long long (*yr_ext_house_id_fn)(void *house, void *context);
typedef void *(*yr_ext_house_find_fn)(unsigned long long id, void *context);

/* Writes the extension state block for the live technos (0 when the layer is
 * off or the state cannot be represented; the reason is logged). */
int yr_ext_save_write(yr_ext_object_id_fn id_of, yr_ext_object_type_fn type_of,
                      yr_ext_site_id_fn site_id_of, yr_ext_cell_xy_fn cell_xy_of,
                      yr_ext_house_id_fn house_id_of, yr_ext_write_fn write, void *context);
/* Reads and applies a block from yr_ext_save_write. find(id) names the live
 * object and house_of(id) the live house (null when it does not exist).
 * 0 when nothing was applied (logged). */
int yr_ext_save_read(yr_ext_find_fn find, yr_ext_object_type_fn type_of,
                     yr_ext_site_find_fn site_of, yr_ext_cell_at_fn cell_at,
                     yr_ext_house_find_fn house_of, yr_ext_read_fn read, void *context);
```

The host side is then only glue:

```cpp
int yr_ext_save_write(...)
{
    yr_ext::SideTables tables{techno_effects(), techno_shields(), techno_types()};
    yr_ext::SaveContext save;
    save.id_of = [&](void *object) { return (std::uint64_t)id_of(object, context); };
    save.type_name_of = [&](void *object) { char const *n = type_of ? type_of(object, context) : nullptr; return n ? n : ""; };
    yr_ext::SavedState state;
    std::vector<std::uint8_t> bytes;
    yr_ext::SaveError error = yr_ext::snapshot(tables, save, state);
    if (error == yr_ext::SaveError::none) error = yr_ext::encode(state, bytes);
    if (error != yr_ext::SaveError::none) { log; return 0; }
    return write(context, bytes.data(), (int)bytes.size());
}
```

and the engine side supplies `id_of` as `(u64)(u32)((TechnoClass*)o)->Fetch_ID()`
(0 or negative ids skipped), `type_of` as
`((TechnoClass*)o)->Techno_Type_Class()->Name()`, and `find` by walking the
techno vectors (`Units`, `Infantry`, `Buildings`, `Aircraft`) comparing
`Fetch_ID()`.

### 9.4 Pointer-reuse hazards

1. `ExtMap` keys are raw pointers. An object destroyed without
   `yr_ext_techno_destroy` leaves its entry behind, and a new object allocated
   at the same address inherits the old effects and shield. The existing host
   test `one_attach_effect` covers the normal destroy path; the load-begin
   clear covers the rest.
2. During a load the old scenario's objects are destroyed by
   `Clear_Scenario()` while the new ones are constructed - the same addresses
   are reused - so the tables must be cleared at load begin, before any new
   object can take an old address.
3. Object ids: `Fetch_ID()` is unique at save time, but after a load the
   `ScenarioClass::UniqueID` counter must be at or above every loaded id, or a
   new object reuses one. The scenario image is saved and restored (it
   contains `UniqueID`), so this holds; still, a debug check after load
   (`UniqueID > max loaded id`) is cheap insurance. Ids 0 and negative values
   (the game uses -2 for some sentinels) must be excluded by `id_of`.
4. The registries keep type objects across rules reloads and mod switches. A
   name saved under one mod can resolve to a type that the current mod no
   longer uses (its fields were updated in place). That is the intended
   identity behavior, but a mod switch plus a save load can restore an effect
   whose current fields differ from the saved ones - the saved *state* is exact,
   the type's multipliers come from the current rules. The profile revision
   catches layout changes, not rules changes.
5. `apply` replaces only the objects named in the stream. A stale entry for a
   destroyed object must be gone (hazard 1/2) or it stays and can be hit by a
   reused address later.
6. A save taken mid-frame is fine (the game loop is synchronous), but the block
   must be written after every object's own save (end of `Put_All`) so ids and
   state are from one instant.
7. `AttachEffectList::attach` enforces the *current* caps and groups. A save
   restored under changed rules can be unrestorable - handled by an explicit
   error (section 5), never by a silent partial stack.

## 10. Multiplayer and determinism notes

`snapshot` sorts by id and every field is fixed-width, so the same state gives
the same bytes on every host and every run (tested). The block contains no
pointers or addresses, so it cannot leak process layout into a save and is
stable across runs. Whether a modded multiplayer game requires the extension
block for sync parity is an engine-integration question outside this module.
