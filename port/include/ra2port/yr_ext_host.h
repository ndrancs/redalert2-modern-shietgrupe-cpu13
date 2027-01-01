/* SPDX-License-Identifier: GPL-3.0-or-later */
/* The extension layer's host side (batches B1-B7, PHOBOS-PORT-PLAN.md): the YR
 * units call these C functions, implemented in ra2_port
 * (port/src/yr_ext_host.cpp).
 *
 * Why a C bridge: the registries and side tables are C++ with libc++, but the
 * YR units are compiled with _WIN32 defined for the VC6 headers, and libc++
 * then takes its MSVC/Windows configuration against bionic and does not
 * compile (verified with the NDK 27 toolchain). ra2_port is compiled in the
 * host environment, where libc++ is used correctly by the whole port layer,
 * so all of the extension logic lives there and the units only pass opaque
 * engine pointers and strings across.
 *
 * Plain C on purpose: include it from a unit together with the game headers. */
#ifndef RA2PORT_YR_EXT_HOST_H
#define RA2PORT_YR_EXT_HOST_H

#ifdef __cplusplus
extern "C" {
#endif

/* Reads a value from the engine's INI (the returned string is valid until the
 * next read). */
typedef char const *(*yr_ext_read_fn)(void *context, char const *section, char const *key);

/* Calls emit(emit_context, name) for each key of the section, in file order,
 * and returns how many there were. */
typedef int (*yr_ext_entries_fn)(void *context, char const *section,
                                 char const *(*emit)(void *emit_context, char const *name),
                                 void *emit_context);

/* The engine's armor type name (armor.hh's ArmorType order). */
typedef char const *(*yr_ext_armor_name_fn)(int index);

/* The rules load pass: replaces the registries, reads [ArmorTypes],
 * [AttachEffectTypes], [ShieldTypes] and the per-type data. The overlay file
 * named by RA2_NATIVE_EXT_INI (when set) is asked first. */
void yr_ext_load_rules(yr_ext_read_fn read, yr_ext_entries_fn entries,
                       yr_ext_armor_name_fn armor_name, int armor_count, void *context);

/* Re-reads [RadiationTypes] from the retained rules source after Rule->Initialize
 * has populated yr_ext_rad_defaults, without clearing [ArmorTypes] or ini_values(). */
void yr_ext_reload_rad_types(void);

/* Returns 1 if a rules source is currently retained between preload and post-load. */
int yr_ext_has_rules_source(void);

/* Caches one techno type's AttachEffect.AttachTypes, keyed by the type's
 * pointer (call for every type after yr_ext_load_rules). */
void yr_ext_cache_type(void const *type_key, char const *type_name);

/* Caches one warhead type's Versus.<armor> values, keyed by its pointer (call
 * for every warhead after yr_ext_load_rules). */
void yr_ext_cache_warhead(void const *warhead_key, char const *warhead_name);
void yr_ext_cache_warhead_ex(void const *warhead_key, char const *warhead_name,
                             double const *verses, int verse_count);

/* The armor registry index of a name when it is one of the extension's own
 * armor types (never an engine one), else -1: the engine's own lookup then
 * handles it, so its indices keep their meaning. */
int yr_ext_armor_index(char const *name);

/* A warhead's damage multiplier for an extension armor index (>= the engine's
 * armor count; the unit side reads the engine's own entries itself). */
double yr_ext_warhead_versus(void const *warhead, int armor);
/* Writes the cached versus multiplier (including Versus.<stock_armor>= overrides)
 * to *out and returns 1 when present, else 0. */
int yr_ext_warhead_versus_cached(void const *warhead, int armor, double *out);
/* Returns 1 if the warhead specifies AllowZeroDamage=yes, else 0. */
int yr_ext_warhead_allow_zero_damage(void const *warhead);
/* Returns CellSpread.MaxAffect (>0) if set on the warhead, else -1. */
int yr_ext_warhead_cell_spread_max_affect(void const *warhead);
/* Optional explicit Ares Versus.<armor>.ForceFire/Retaliate/PassiveAcquire flag:
 * which is 0=ForceFire, 1=Retaliate, 2=PassiveAcquire. Returns -1 when unset. */
int yr_ext_warhead_versus_flag(void const *warhead, int armor, int which);

/* The host registry's armor count and a type's name, for the combined build's
 * agreement check against the other layer's registry (PLANTOMODS M1). */
int yr_ext_armor_count(void);
char const *yr_ext_armor_name(int index);

/* The targeting flags that follow from a versus value when the layer has no
 * explicit flags of its own (the game's thresholds; yr/glue/yr_warhead.hpp). */
void yr_ext_versus_flags(double value, int *force_fire, int *retaliate, int *passive_acquire);

/* ---- weapon extensions ([Weapon] LaserThickness, IsSingleColor, Burst.Delays,
 * OmniFire.TurnToTarget, ExtraWarheads; yr/glue/yr_weapon.hpp) - read in the post-load
 * pass by yr_ext_cache_weapon_type, so no WeaponTypeClass::Read_INI row is edited. */

/* The weapon's laser thickness (the engine's fallback when it names none). */
int yr_ext_weapon_laser_thickness(void const *type_key, int fallback);
/* The weapon's laser duration (the engine's fallback when it names none). */
int yr_ext_weapon_laser_duration(void const *type_key, int fallback);
/* The weapon's LaserOuterColor RGB override: returns 1 when set, else 0. */
int yr_ext_weapon_laser_outer_color(void const *type_key, int *r, int *g, int *b);
/* IsSingleColor: draw the beam like a house-colour one, with its inner colour. */
int yr_ext_weapon_single_color(void const *type_key);
/* Burst.Delays for one shot: -1 means the engine's own logic. */
int yr_ext_weapon_burst_delay(void const *type_key, int burst_index);
/* FireOnce.ResetSequence on the selected weapon; defaults to true. */
int yr_ext_weapon_fire_once_reset_sequence(void const *type_key);
/* ROF.RandomDelay, falling back to the CombatDamage rules range. */
void yr_ext_weapon_rof_random_delay(void const *type_key, int *minimum, int *maximum);
/* DiskLaser.Radius; the caller supplies the engine's 240-pixel default. */
double yr_ext_weapon_disk_laser_radius(void const *type_key, double fallback);
/* OmniFire.TurnToTarget for a weapon that already has OmniFire=yes. */
int yr_ext_weapon_omni_turn(void const *type_key);
/* Phobos WeaponType CanTarget/CanTargetHouses/health/veterancy/IronCurtained gate. */
int yr_ext_weapon_can_target(void const *weapon_key, int target_kind, int is_owner,
                             int is_ally, int is_neutral, double health_frac,
                             int vet_level, int iron_curtained);
/* ChargeTurret.Delays for one burst shot (the last repeats): the engine's
 * rearm delay when the weapon names none or the entry is not positive. */
int yr_ext_weapon_charge_turret(void const *type_key, int burst_index, int fallback);
/* One ExtraWarheads decision: the listed index (-1 none), its damage and whether a
 * full detonation was asked for. The two dice values are in [0,1). */
int yr_ext_weapon_extra_warhead(void const *type_key, int weapon_damage, double dice0, double dice1,
                               int *damage, int *full);
/* The warhead name of an ExtraWarheads index ("" when out of range). */
char const *yr_ext_weapon_extra_warhead_name(void const *type_key, int index);

/* ---- EBolt extensions ([Weapon] Bolt.Color1-3, Bolt.Disable1-3, Bolt.Arcs;
 * yr/glue/yr_ebolt.hpp) - a host side table keyed by the EBolt pointer, filled when
 * the engine creates the bolt from its weapon and erased with it. */

/* The bolt was created for this weapon: takes its strand colours, the disabled
 * strands and the arc count. */
void yr_ext_ebolt_create(void *bolt, void const *weapon_key);
/* Bolt.Duration translated to the engine's lifetime exponent for one bolt. */
int yr_ext_ebolt_lifetime(void *bolt, int fallback);
/* The bolt is gone: a reused address inherits nothing. */
void yr_ext_ebolt_destroy(void *bolt);
/* Whether the bolt has Bolt.* settings at all: 0 means the engine's own three
 * arcs are drawn unchanged. */
int yr_ext_ebolt_active(void *bolt);
/* The arc bound the draw loop uses (the engine's fallback when unnamed). */
int yr_ext_ebolt_arcs(void *bolt, int fallback);
/* Whether one strand (0-2) is drawn. */
int yr_ext_ebolt_drawn(void *bolt, int strand);
/* One strand's colour components: 1 when the weapon names them, 0 for the
 * engine's own palette colour. */
int yr_ext_ebolt_color(void *bolt, int strand, int *red, int *green, int *blue);

/* ---- laser trails ([LaserTrailTypes], TechnoType LaserTrail.Types;
 * yr/glue/yr_lasertrail.hpp) - a host side table keyed by the TechnoClass
 * pointer. The engine seam feeds each update's position and draws the segments. */

/* The techno's trails from its type's comma-separated type list (unknown names
 * skipped; an empty list clears them). */
void yr_ext_techno_trails_init(void *techno, char const *type_list);
/* One update: ages every trail and records this position. */
void yr_ext_techno_trails_update(void *techno, int x, int y, int z);
/* The techno is gone: a reused address inherits nothing. */
void yr_ext_techno_trails_destroy(void *techno);
/* How many trails the techno has, and for one of them: its colour settings
 * (1 when the type resolves), how many points it holds, and one point. */
int yr_ext_techno_trails_count(void *techno);
int yr_ext_techno_trail_info(void *techno, int index, int *house_color, int *red, int *green, int *blue);
int yr_ext_techno_trail_style(void *techno, int index, int *thickness, int *fade_duration);
int yr_ext_techno_trail_points(void *techno, int index);
int yr_ext_techno_trail_point(void *techno, int index, int point, int *x, int *y, int *z);
int yr_ext_techno_trail_point_age(void *techno, int index, int point);

/* ---- AttachEffect animations (AttachEffect Animation=) ----
 * The host reconciles the effects' anim names once per techno update and queues
 * create/remove requests; the glue drains them and owns the AnimClass objects
 * (yr/glue/yr_attacheffect.hpp). */

/* Requests waiting to be drained (0 create, 1 remove). */
int yr_ext_pending_anim_count(void);
/* Takes the oldest request: returns the techno, writes remove, the anim type
 * name and, for a remove, the AnimClass pointer to delete (null for a create).
 * Returns null when the queue is empty. */
void *yr_ext_pending_anim_take(int *remove, char *type_name, int size, void **anim);
/* The glue created the anim: remembers its pointer for the later remove. */
void yr_ext_pending_anim_created(void *techno, char const *type_name, void *anim);

/* ---- trigger event extensions (yr/glue/yr_aiext.hpp) ----
 * 1 when a Phobos extended trigger event stays tripped (persistable), -1 when
 * the engine or Ares must answer. */
int yr_ext_event_persistable(int event_kind);

/* Drops the rules source: after this the caching functions are no-ops (the
 * engine's INI is not kept beyond the load pass). */
void yr_ext_source_release(void);

/* The techno path: attach on creation, tick each frame, scale damage (the
 * source's firepower, then the target's shield and armor), forget on
 * destruction (all keyed by the techno's pointer). */
void yr_ext_techno_init(void *techno, void const *type_key, char const *type_name);
/* One update. type_key lets the host notice an in-place type conversion (Ares's
 * Convert.Water/Land, a Phobos transformation): the old type's own effects and
 * shield are replaced by the new type's once, before the tick (PLANTOMODS M1). */
int yr_ext_techno_has_effects(void *techno);
void yr_ext_techno_ai(void *techno, void const *type_key, char const *type_name);
/* DiscardOn=: evaluates the attached effects against a snapshot of the techno
 * state and drops the ones whose condition matched. Returns how many went.
 * The engine booleans are passed as ints; land_type/mission/sequence may be
 * null; health_ratio is Health / Strength (0..1). */
int yr_ext_techno_discard(void *techno, int moving, int harvesting, int selling, int undeploying,
                          int draining, int has_target, int distance, int weapon_range,
                          int ammo, double health_ratio, char const *land_type, char const *mission,
                          int controlled_by_human, int is_infantry, char const *sequence,
                          int invoker_died, int owner_changed);
/* Ares AttachEffect.DiscardOnEntry: removes marked effects when a techno
 * successfully leaves the map by entering a transport or building. */
int yr_ext_techno_discard_on_entry(void *techno);
int yr_ext_techno_damage(void *techno, void *source, int damage);
/* Full combat damage seam with warhead extensions (Crit, Shield.Penetrate/Break,
 * AttachEffect.AttachTypes/RemoveTypes/RemoveGroups). crit_roll is a deterministic
 * value in [0, 9999] (only queried when yr_ext_warhead_has_crit(warhead) != 0). */
int yr_ext_warhead_has_crit(void const *warhead);
int yr_ext_warhead_crit_affects(void const *warhead, int rtti_kind);
int yr_ext_warhead_affects_house(void const *warhead, int is_owner, int is_ally);
int yr_ext_warhead_nonprovocative(void const *warhead);
int yr_ext_warhead_transact_money(void const *warhead);
/* Phobos WarheadType runtime queries (yr/glue/yr_warhead.hpp): */
int yr_ext_warhead_can_affect_target(void const *warhead, double health_frac, int in_air, int is_neutral);
double yr_ext_warhead_house_damage_mult(void const *warhead, int is_owner, int is_ally, int is_enemy, int is_berzerk);
int yr_ext_warhead_hit_flags(void const *warhead);
/* Applies an Ares inline AttachEffect.* defined directly on a warhead section
 * (including zero-damage hits). No-op when the warhead has none. */
void yr_ext_warhead_apply_ares_effects(void *techno, void const *warhead_key);
int yr_ext_warhead_return_info(void const *warhead, char *name_out, int name_cap, int *damage_out, double *chance_out);
int yr_ext_warhead_reveal_gap(void const *warhead, int *reveal_out, int *gap_out);
int yr_ext_type_initial_strength(void const *type_key);
int yr_ext_techno_damage_ex(void *techno, void *source, void const *warhead, int damage, int crit_roll);
void yr_ext_techno_destroy(void *techno);
/* A techno's speed after its AttachEffect speed multipliers (the engine's
 * FootClass::Current_Speed). */
int yr_ext_techno_speed(void *techno, int speed);
/* A techno's rearm delay after its AttachEffect ROF multipliers (the engine's
 * TechnoClass::Rearm_Delay). */
int yr_ext_techno_rof(void *techno, int rof);
/* A techno's weapon range after its active AttachEffect WeaponRange.* values. */
int yr_ext_techno_weapon_range(void *techno, int range);
/* Returns 1 when an active AttachEffect has DisableWeapons=yes (TechnoClass::Can_Fire). */
int yr_ext_techno_weapons_disabled(void *techno);
/* True when TechnoClass::Can_Fire must retain its bridge-coordinate checks. */
int yr_ext_techno_canfire_bridge_checks(int bridge_mismatch, int target_in_air);
/* Per-infantry, one-shot FireOnce sequence suppression; state is consumed once. */
int yr_ext_infantry_mark_fire_once(void *infantry, void const *weapon_type);
int yr_ext_infantry_consume_fire_once_skip(void *infantry);
/* The shield bar (Phobos DrawShieldBar): 0 when the techno has no shield type (or
 * Pips.HideIfNoStrength hides an empty one). Writes the number of filled pips for
 * `length`, the PIPS.SHP frame for the current condition (the engine's thresholds
 * are the fallbacks), the empty frame and the bracket delta. */
int yr_ext_shield_pips(void *techno, int is_building, int length, double rule_yellow, double rule_red,
                       int *filled, int *frame, int *empty_frame, int *delta);

/* Extension state in the game's save stream (PLANTOMODS M1, docs/PHOBOS-PERSISTENCE.md).
 * The state is one length-prefixed block after the engine's own data, keyed by stable
 * object ids and type names, never pointers. */

typedef unsigned long long (*yr_ext_object_id_fn)(void *object, void *context);
typedef char const *(*yr_ext_object_type_fn)(void *object, void *context);
typedef int (*yr_ext_write_fn)(void *context, void const *data, int size);
typedef int (*yr_ext_save_read_fn)(void *context, void *data, int size);
typedef void *(*yr_ext_find_fn)(unsigned long long id, void *context);
/* The RadSite section's identity: a live site's stable id, the site a saved id
 * names (null when it no longer exists), and a cell's coordinates both ways. */
typedef unsigned long long (*yr_ext_site_id_fn)(void *site, void *context);
typedef void *(*yr_ext_site_find_fn)(unsigned long long id, void *context);
typedef int (*yr_ext_cell_xy_fn)(void *cell, int *x, int *y, void *context);
typedef void *(*yr_ext_cell_at_fn)(int x, int y, void *context);
typedef unsigned long long (*yr_ext_house_id_fn)(void *house, void *context);
typedef void *(*yr_ext_house_find_fn)(unsigned long long id, void *context);

/* Writes the u32 length and the encoded state of the live technos, then the RadSite
 * section (per-site type and per-cell levels, keyed by stable ids). Returns the bytes
 * written (0 when the layer is off or the state cannot be represented - the reason is
 * logged - after writing a 0 length in the error case, so the save stays valid). */
int yr_ext_save_write(yr_ext_object_id_fn id_of, yr_ext_object_type_fn type_of,
                      yr_ext_site_id_fn site_id_of, yr_ext_cell_xy_fn cell_xy_of,
                      yr_ext_house_id_fn house_id_of,
                      yr_ext_write_fn write, void *context);
/* Reads the u32 length and that many bytes, and applies them if they validate. find(id)
 * names the live object (null when it no longer exists), site_of(id) the live site and
 * cell_at(x,y) the cell. A block written before the RadSite section existed has only the
 * techno part. Returns the bytes read (0 when there is no block, it is over the limit, or
 * it does not apply - the reason is logged). */
int yr_ext_save_read(yr_ext_find_fn find, yr_ext_object_type_fn type_of,
                     yr_ext_site_find_fn site_of, yr_ext_cell_at_fn cell_at,
                     yr_ext_house_find_fn house_of,
                     yr_ext_save_read_fn read, void *context);
/* Clears the per-object tables at the start of a load (never the type registries: the
 * rules are reloaded during the same load). */
void yr_ext_save_begin(void);

/* ---- projectile trajectories (Phobos Straight, first cut) ----
 * The per-bullet guidance state is a host side table keyed by the BulletClass
 * pointer (yr/glue/yr_trajectory_engine.hpp): nothing is added to the engine's
 * saved classes, and every call is a no-op when the layer is off or the bullet's
 * type has no trajectory, so the vanilla path is unchanged then. Coordinates are
 * leptons; velocity is leptons per frame. */

/* Caches one bullet type's trajectory data ([120MM] Trajectory=..., Trajectory.Speed,
 * Trajectory.Straight.*), keyed by the BulletTypeClass pointer (call for every bullet
 * type after yr_ext_load_rules). */
void yr_ext_cache_bullet_type(void const *type_key, char const *type_name);

/* Unlimbo: creates the bullet's state and aims the launch velocity (adjusted in
 * place). can_lead says the target is a foot object (the target's velocity can be
 * estimated from its position one frame later). */
void yr_ext_bullet_unlimbo(void *bullet, void const *type_key,
                           int source_x, int source_y, int source_z,
                           int target_x, int target_y, int target_z,
                           int can_lead,
                           double *velocity_x, double *velocity_y, double *velocity_z);
void yr_ext_bullet_unlimbo_ex(void *bullet, void const *type_key,
                              int source_x, int source_y, int source_z,
                              int target_x, int target_y, int target_z,
                              int can_lead, double gravity,
                              double *velocity_x, double *velocity_y, double *velocity_z);

/* One update before the engine moves the bullet (position is the current Location,
 * target the target's current coordinate, gravity the value the engine's move will
 * subtract). Returns 1 when the bullet should detonate this frame. The lead, when
 * it is solved here, writes the new aim to target_out and the velocity in place.
 * Returns 0 without touching anything when the bullet has no trajectory state. */
int yr_ext_bullet_ai(void *bullet,
                     int position_x, int position_y, int position_z,
                     int target_x, int target_y, int target_z,
                     double gravity,
                     int *target_out_x, int *target_out_y, int *target_out_z,
                     double *velocity_x, double *velocity_y, double *velocity_z);

/* The in-place BulletClass::Load: erase before the placement new, re-create the
 * guidance from the saved fields after it (nothing of ours is in the stream). */
void yr_ext_bullet_load_begin(void *bullet);
void yr_ext_bullet_load_end(void *bullet, void const *type_key,
                            int position_x, int position_y, int position_z,
                            int target_x, int target_y, int target_z);

/* The bullet is gone: its entry is erased so a reused address inherits nothing. */
void yr_ext_bullet_destroy(void *bullet);

/* ---- multi-type radiation fields (Phobos RadSite, first cut) ----
 * The per-site and per-cell state is a host side table keyed by the RadSiteClass
 * and CellClass pointers (yr/glue/yr_radsite.hpp is the pure model): nothing is
 * added to the engine's saved classes, and every call is a no-op when the layer
 * is off or the site has no RadType. A site gets a RadType from the weapon that
 * created it (WeaponType RadType=), cached by yr_ext_cache_weapon_type. */

/* The engine's [Radiation] values, read before yr_ext_load_rules: a RadType's
 * absent field falls back to them. warhead_name may be null. */
void yr_ext_rad_defaults(int level_max, int level_delay, int light_delay, int application_delay,
                         int duration_multiple, double level_factor, double light_factor,
                         double tint_factor, int red, int green, int blue,
                         int use_global_application_delay, char const *warhead_name);

/* Caches one weapon type's RadType= name, keyed by the WeaponTypeClass pointer
 * (call for every weapon after yr_ext_load_rules). A weapon without the key
 * gets no type: the radiation stays the engine's own. */
void yr_ext_cache_weapon_type(void const *type_key, char const *type_name);
/* Whether this weapon type has a RadType (so a second site may be made). */
int yr_ext_weapon_has_rad_type(void const *weapon_type);

/* ---- AnimType extensions (XDrawOffset, Crater.DestroyTiberium; yr/glue/yr_anim.hpp) ----
 * Cached per AnimTypeClass pointer by the AnimTypeClass::Read_INI seam. */
void yr_ext_cache_anim_type(void const *type_key, char const *x_offset, char const *crater_destroy_tiberium,
                            char const *detached_report, char const *tiled_interval,
                            char const *tiled_align_to_center, char const *theater_palette);
int yr_ext_anim_x_offset(void const *type_key, int fallback);
/* Whether a crater destroys the tiberium under it: the type's Crater.DestroyTiberium,
 * else the [General] AnimCraterDestroyTiberium, else the engine's fallback. */
int yr_ext_anim_crater_destroy_tiberium(void const *type_key, int fallback);
/* The type's DetachedReport voice index, or -1 when it has none. */
int yr_ext_anim_detached_report(void const *type_key);
/* The tiled draw height (Tiled.Interval when > 0), or the engine's fallback. */
int yr_ext_anim_tiled_interval(void const *type_key, int fallback);
/* Tiled.AlignToCenter: 0 for the centered default, else the fallback. */
int yr_ext_anim_tiled_align_to_center(void const *type_key, int fallback);
/* TheaterPalette: 1 to use the theater palette (the default), 0 to keep the type's. */
int yr_ext_anim_theater_palette(void const *type_key, int fallback);
/* HideIfNoOre.Threshold as its absolute value (the generic INI table), 0 if absent. */
int yr_ext_anim_hide_if_no_ore(void const *type_key);
/* ExtraShadow (default true): 1 to draw the extra shadow. */
int yr_ext_anim_extra_shadow(void const *type_key);
/* [General] FixRepairStepCost (default off): keep the repair-step division in
 * floating point. */
int yr_ext_fix_repair_step_cost(void);
/* Read a boolean from the active [General] rules section, preserving fallback
 * when the extension layer or rules source is unavailable. */
int yr_ext_general_bool(char const *key, int fallback);
/* The engine's repair cost, with the fix when the flag is on (yr_repair.hpp math). */
int yr_ext_repair_step_cost(int raw_cost, int max_strength, int repair_step, int repair_percent);
/* TechnoType DrainMoneyAmount / DrainMoneyFrameDelay (the generic INI table), or
 * the engine's fallback. A non-positive delay keeps the fallback. */
int yr_ext_techno_drain_money_amount(void const *type_key, int fallback);
int yr_ext_techno_drain_money_frame_delay(void const *type_key, int fallback);
/* UnitType DefaultMirageDisguises (the generic INI table): the count (0: no
 * override) and the name at index (wrapped), copied into out. */
int yr_ext_default_mirage_disguise_count(void const *type_key);
bool yr_ext_default_mirage_disguise(void const *type_key, int index, char *out, int size);
/* BuildingType BuildingOccupyROFMult / BuildingBunkerROFMult (the generic INI
 * table), or the engine's fallback. */
double yr_ext_techno_occupy_rof_multiplier(void const *type_key, double fallback);
double yr_ext_techno_bunker_rof_multiplier(void const *type_key, double fallback);
/* BuildingType ConsideredVehicle (the generic INI table): -1 absent, else 0/1. */
int yr_ext_building_considered_vehicle(void const *type_key);
/* AnimType Layer.UseObjectLayer (the generic INI table): -1 absent, else 0/1. */
int yr_ext_anim_use_object_layer(void const *type_key);
/* TerrainType IsPassable, else [General] Terrain.IsPassable / Tibtree.IsPassable
 * (tiberium-spawning terrain), else 0: may this terrain be walked over? */
int yr_ext_terrain_passable(void const *type_key, int spawns_tiberium);
/* TechnoType UseDisguiseMovementSpeed, else [General] UseDisguiseMovementSpeed
 * (default off): does a disguised unit move at its disguise's speed? */
int yr_ext_techno_use_disguise_speed(void const *type_key);
/* BuildingType FactoryPlant.MaxCount (the generic INI table), or the fallback. */
int yr_ext_factory_plant_max_count(void const *type_key, int fallback);
/* Per-product restrictions for Phobos FactoryPlant.AllowTypes / DisallowTypes.
 * Restricted plants are evaluated by TechnoTypeClass::Cost_Of/GetRefund; they
 * must not also enter the house-wide category multiplier. */
int yr_ext_factory_plant_is_restricted(void const *type_key);
int yr_ext_factory_plant_applies(void const *type_key, char const *product_name);
double yr_ext_techno_factory_plant_multiplier(void const *type_key);
/* BuildingType Units_RepairRate (the generic INI table), or the fallback. */
double yr_ext_building_units_repair_rate(void const *type_key, double fallback);
/* [General] AttackMove.IgnoreWeaponCheck (default off): may a type attack-move
 * without a primary weapon? */
int yr_ext_attack_move_ignore_weapon_check(void);
/* The per-category counting of the factory-plant cost multipliers: begin clears
 * the counts; counts(type_index, max_count) returns 0 when this plant is over its
 * cap (max_count -1: unlimited) and increments the count otherwise. */
void yr_ext_cost_multipliers_begin(void);
int yr_ext_factory_plant_counts(int type_index, int max_count);

/* AircraftType CurleyShuffle (yr/glue/yr_aircraft.hpp): the type's override of
 * the rules value, cached by the type pass, or the engine's fallback. */
int yr_ext_aircraft_curley_shuffle(void const *type_key, int fallback);

/* HarvesterDumpRate (yr/glue/yr_ext_registry.hpp): the unit type's dump rate,
 * or the engine's fallback. */
double yr_ext_unit_harvester_dump_rate(void const *type_key, double fallback);
/* HarvesterLoadRate: the same for the load rate. */
double yr_ext_unit_harvester_load_rate(void const *type_key, double fallback);
/* Bullet Gravity= (and the floater half): the adjusted gravity, or the engine's. */
double yr_ext_bullet_gravity(void const *type_key, double fallback, int floater);
void yr_ext_bullet_cluster_scatter_bounds(void const *type_key, int *minimum, int *maximum);
/* BulletType AAOnly: this bullet may only engage air targets. */
int yr_ext_bullet_aa_only(void const *type_key);
/* Bitmask: 1=SubjectToLand, 2=SubjectToWater, 4=Parachuted. */
int yr_ext_bullet_subject_flags(void const *type_key);
/* BulletType MissileSafetyAltitude: the altitude below which a missile is not
 * force-detonated, or the engine's fallback. */
int yr_ext_bullet_safety_altitude(void const *type_key, int fallback);

/* Parallel AI queue tracking (yr/glue/yr_parallel_queue.hpp): the factory a
 * house is producing from per category (0 building, 1 vehicle, 2 navy,
 * 3 infantry, 4 aircraft). claim returns 1 when the slot was free (or already
 * this factory), 0 when another factory holds it; clear removes only a match. */
typedef int (*yr_ext_build_limit_owned_fn)(void *context, char const *type_name,
                                           int include_deploy,
                                           char const *const *upgrade_targets,
                                           int upgrade_target_count,
                                           int *supported);
typedef int (*yr_ext_build_limit_queued_fn)(void *context, char const *type_name,
                                            int *supported);
/* count is -1 for all queued copies, otherwise the exact requested count;
 * return nonzero when the type was resolved and the operation was applied. */
typedef int (*yr_ext_build_limit_remove_fn)(void *context, char const *type_name,
                                            int count);
/* Returns 1 when buildable, -1 when temporarily blocked. `handled` is 1 only
 * when a configured rule was fully evaluated; unsupported inputs are logged
 * and leave vanilla buildability in control. */
int yr_ext_build_limit_group(void const *type_key, void *context,
                             yr_ext_build_limit_owned_fn owned,
                             yr_ext_build_limit_queued_fn queued,
                             yr_ext_build_limit_remove_fn remove_queue,
                             int include_queued, int *handled);
void yr_ext_build_limit_add_powerup_target(void const *type_key, char const *target_name);
int yr_ext_house_factory_claim(void *house, int category, void *factory);
void yr_ext_house_factory_clear(void *house, int category, void *factory);
void yr_ext_house_factory_destroyed(void *factory);

/* The generic INI value table (class-A conversion): the seam dumps a type's
 * whole INI section, the consumers parse typed values. Empty values remain
 * present so documented empty-list overrides can be distinguished from an
 * absent key. Passing NULL erases a key. */
void yr_ext_ini_store(void *type_key, char const *key, char const *value);
char const *yr_ext_ini_string(void const *type_key, char const *key);
int yr_ext_ini_has(void const *type_key, char const *key);
int yr_ext_ini_int(void *type_key, char const *key, int fallback);
double yr_ext_ini_double(void *type_key, char const *key, double fallback);
int yr_ext_ini_bool(void *type_key, char const *key, int fallback);

/* Ares-documented Prerequisite.Lists/List0/List# adapter. The callback returns
 * 1 when the house satisfies a named building prerequisite, 0 when it does
 * not, and -1 when the name/input is unsupported. Return 0 to let the game's
 * default prerequisite check run, 1 when an alternate list satisfies it, and
 * -1 when List0 replaces the default but no configured list is satisfied. */
typedef int (*yr_ext_prerequisite_owned_fn)(void *context, char const *building);
int yr_ext_prerequisite_alternatives(void const *type_key, void *context,
                                     yr_ext_prerequisite_owned_fn owned);
/* Ares-documented Prerequisite.Negative adapter: 1 blocks construction,
 * 0 allows the engine's normal prerequisite path, -1 means unsupported input. */
int yr_ext_negative_prerequisites(void const *type_key, void *context,
                                  yr_ext_prerequisite_owned_fn owned);
/* Ares-documented Prerequisite.RequiredTheaters adapter: 1 allows the current
 * theater, 0 blocks it, -1 means unsupported input (masked by the engine). */
int yr_ext_required_theater(void const *type_key, char const *current_theater);
/* Ares-documented StolenTechIndex / Prerequisite.StolenTechs side state. */
int yr_ext_house_mark_stolen_tech(void *house_key, int index);
int yr_ext_house_has_stolen_tech(void const *house_key, int index);
int yr_ext_prerequisite_stolen_techs(void const *type_key, void const *house_key);

/* Ares FactoryOwners policy. owner IDs and permanent_plan_mask use the
 * engine's 0..31 country indices. Returns 1 allowed, 0 denied, and -1 for
 * malformed configured input (the caller must mask unsupported input). */
typedef int (*yr_ext_factory_owner_resolve_fn)(void *context, char const *country);
int yr_ext_factory_owners_configured(void const *type_key);
int yr_ext_factory_owners_allowed(void const *type_key, int const *live_origins,
                                  int origin_count, unsigned int permanent_plan_mask,
                                  int is_building, int is_ai,
                                  yr_ext_factory_owner_resolve_fn resolve, void *context);
int yr_ext_building_factory_owner_register(void *building_key, int initial_owner);
int yr_ext_building_factory_owner(void const *building_key);
int yr_ext_building_factory_owner_capture(void *building_key, void const *building_type_key,
                                          void *new_house_key);
void yr_ext_building_factory_owner_forget(void *building_key);
unsigned int yr_ext_house_factory_plan_mask(void const *house_key);
int yr_ext_building_steal_tech(void const *building_type_key, void *house_key);

/* The site the weapon created (or added to) takes the weapon's RadType; the
 * first type a site has stays. The firing house and invoker techno are kept
 * when the type's RadHasOwner / RadHasInvoker ask for them. No-op without one. */
void yr_ext_radsite_set_type(void *site, void const *weapon_type, void *house, void *invoker);

/* The site is gone: its entry and every cell entry it made are erased. */
void yr_ext_radsite_forget(void *site);

/* The site's RadType delays, or the engine's fallback when it has no type. */
int yr_ext_radsite_level_delay(void *site, int fallback);
int yr_ext_radsite_light_delay(void *site, int fallback);
/* The site's RadType RadDurationMultiple, or the engine's fallback. */
int yr_ext_radsite_duration_multiple(void *site, int fallback);

/* Several sites on one base cell (Phobos keeps a list per cell; the engine keeps
 * one pointer): a typed detonation on a cell that already has a site makes a
 * second site, tracked here with the cell and the engine's first site. */
void yr_ext_radsite_track_extra(void *site, void *cell, void *primary);
/* Drops a dead site from its cell's list; writes the cell and returns the site
 * the engine's cell pointer should hold now (null when none is left). */
void *yr_ext_radsite_forget_extra(void *site, void **cell);

/* The site's RadType colour and factors, written over the engine's when it has
 * a type (never touched otherwise). */
void yr_ext_radsite_activate_color(void *site, int *red, int *green, int *blue,
                                   double *light_factor, double *tint_factor);

/* One engine update of one cell: phase 0 = Radiate, 1 = Deactivate. The
 * per-site level is kept in the cell's list (capped at the type's LevelMax on
 * Radiate). */
void yr_ext_radsite_update(void *site, void *cell, int phase, int level);

/* The DecreaseRadiation step: the engine passes the falloff amount before its
 * division, so the host can recompute the remaining level with the type's own
 * RadLevelDelay (Phobos: amount / LevelSteps * (RadTimeLeft / LevelDelay) and
 * assign it). fallback_delay is the engine's RadLevelDelay. */
void yr_ext_radsite_decrease(void *site, void *cell, double amount, int level_steps,
                             int rad_time_left, int fallback_delay);

/* One damage application from a cell's radiation, per RadType: each hit is
 * passed to apply(context, type, damage, warhead, house, invoker) in Phobos's
 * order (the site's RadHasOwner/RadHasInvoker context; null when not kept).
 * Returns 1 when the cell has typed radiation (the engine's own damage is then
 * skipped, even if nothing applies this frame), 0 when it has none (the
 * engine's path runs). `frame` is the game's CurrentFrame, for the per-type
 * RadApplicationDelay. */
typedef void (*yr_ext_rad_apply_fn)(void *context, int type, int damage, void *warhead,
                                    void *house, void *invoker);

int yr_ext_radsite_damage(void *cell, int frame, yr_ext_rad_apply_fn apply, void *context);

#ifdef __cplusplus
}
#endif

#endif /* RA2PORT_YR_EXT_HOST_H */
