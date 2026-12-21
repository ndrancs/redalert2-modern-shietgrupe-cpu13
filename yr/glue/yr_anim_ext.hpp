// SPDX-License-Identifier: GPL-3.0-or-later
// Anim / AnimType extension model (Phobos batch B6c). Adapted from Phobos
// (GPL-3.0) src/Ext/AnimType/Body.{h,cpp}, src/Ext/Anim/Body.{h,cpp},
// src/Ext/Anim/Hooks.cpp and src/Utilities/TemplateDef.h (Animatable<>).
//
// Pure C++ (no game headers): the engine's AnimClass/AnimTypeClass live in
// vendor/ra2-decomp, so this header only keeps the parts that are plain data
// and arithmetic -- the INI vocabulary, the keyframe evaluator and the small
// decisions the Phobos hooks make. The host side (port/src/yr_ext_host.cpp)
// owns the per-type/per-anim side tables and the glue passes engine pointers
// and strings across the C bridge; nothing here touches the engine.
//
// Host-tested by tests/yr_anim_test.cpp (CI compiles it with g++).
#pragma once

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include "yr_ext.hpp"

namespace yr_ext {

// ---------------------------------------------------------------------------
// Small shared vocabulary (Phobos Utilities/Enum.h)
// ---------------------------------------------------------------------------

// Phobos AnimTypeExt::AttachedAnimPosition.
enum class AttachedAnimPosition { Default = 0, Center = 1, Ground = 2 };

inline bool parse_attached_anim_position(std::string const &text, AttachedAnimPosition &out)
{
    if (same_name(text, "default")) { out = AttachedAnimPosition::Default; return true; }
    if (same_name(text, "center") || same_name(text, "centre")) { out = AttachedAnimPosition::Center; return true; }
    if (same_name(text, "ground")) { out = AttachedAnimPosition::Ground; return true; }
    return false;
}

// Phobos AffectedHouse, kept as the engine's bit flags.
enum AffectedHouseBits {
    AffectedHouse_None = 0x0,
    AffectedHouse_Owner = 0x1,
    AffectedHouse_Allies = 0x2,
    AffectedHouse_Enemies = 0x4,
    AffectedHouse_Neutral = 0x8,
    AffectedHouse_All = AffectedHouse_Owner | AffectedHouse_Allies | AffectedHouse_Enemies | AffectedHouse_Neutral
};

// "owner", "allies,enemies", "all", "none", ... (Phobos read<AffectedHouse>).
inline bool parse_affected_house(std::string const &text, int &out)
{
    if (text.empty()) return false;
    int parsed = AffectedHouse_None;
    std::string current;
    auto flush = [&]() -> bool {
        std::string token = current;
        current.clear();
        if (token.empty()) return true;
        struct Name { char const *name; int value; };
        static Name const names[] = {
            {"owner", AffectedHouse_Owner}, {"self", AffectedHouse_Owner},
            {"allies", AffectedHouse_Allies}, {"ally", AffectedHouse_Allies},
            {"enemies", AffectedHouse_Enemies}, {"enemy", AffectedHouse_Enemies},
            {"neutral", AffectedHouse_Neutral},
            {"team", AffectedHouse_Owner | AffectedHouse_Allies},
            {"others", AffectedHouse_Allies | AffectedHouse_Enemies},
            {"all", AffectedHouse_All},
            {"none", AffectedHouse_None},
        };
        for (Name const &item : names) {
            if (same_name(token, item.name)) { parsed |= item.value; return true; }
        }
        return false;
    };
    for (char c : text) {
        if (c == ',') { if (!flush()) return false; }
        else if (c != ' ' && c != '\t' && c != '\r' && c != '\n') current.push_back(c);
    }
    if (!flush()) return false;
    out = parsed;
    return true;
}

// Phobos OwnerHouseKind.
enum class OwnerHouseKind { Default, Invoker, Killer, Victim, Civilian, Special, Neutral, Random };

inline bool parse_owner_house_kind(std::string const &text, OwnerHouseKind &out)
{
    struct Name { char const *name; OwnerHouseKind value; };
    static Name const names[] = {
        {"default", OwnerHouseKind::Default}, {"invoker", OwnerHouseKind::Invoker},
        {"killer", OwnerHouseKind::Killer}, {"victim", OwnerHouseKind::Victim},
        {"civilian", OwnerHouseKind::Civilian}, {"special", OwnerHouseKind::Special},
        {"neutral", OwnerHouseKind::Neutral}, {"random", OwnerHouseKind::Random},
    };
    for (Name const &item : names) {
        if (same_name(text, item.name)) { out = item.value; return true; }
    }
    return false;
}

// Which candidate HouseClass Phobos HouseExt::GetHouseKind would pick. The
// caller resolves the source against its own house pointers.
enum class HouseSource { Default, Invoker, Victim, Civilian, Special, Neutral, Random };

inline HouseSource house_kind_source(OwnerHouseKind kind, bool allow_random, bool has_invoker, bool has_victim)
{
    switch (kind) {
    case OwnerHouseKind::Invoker:
    case OwnerHouseKind::Killer:
        return has_invoker ? HouseSource::Invoker : HouseSource::Default;
    case OwnerHouseKind::Victim:
        return has_victim ? HouseSource::Victim : HouseSource::Default;
    case OwnerHouseKind::Civilian: return HouseSource::Civilian;
    case OwnerHouseKind::Special: return HouseSource::Special;
    case OwnerHouseKind::Neutral: return HouseSource::Neutral;
    case OwnerHouseKind::Random: return allow_random ? HouseSource::Random : HouseSource::Default;
    case OwnerHouseKind::Default:
    default:
        return HouseSource::Default;
    }
}

// ---------------------------------------------------------------------------
// Translucency keyframes: Phobos Animatable<TranslucencyLevel>
// ---------------------------------------------------------------------------
// Phobos's TranslucencyLevel accepts 0/25/50/75 and clamps an interpolated
// value down to the nearest of them. The engine's own TranslucencyLevel field
// (>= 15 means "do not draw") is a different quantity and stays in the glue.

inline int anim_clamp_translucency(int value)
{
    if (value >= 75) return 75;
    if (value >= 50) return 50;
    if (value >= 25) return 25;
    return 0;
}

struct AnimKeyframe {
    double percentage = 0.0;
    int value = 0;
};

// Animatable<T> reduced to the integer payloads the AnimType uses. The
// keyframe list is kept sorted, as Phobos keeps SortedKeyFrames.
struct AnimatableInt {
    int default_value = 0;
    bool interpolate = false;
    std::vector<AnimKeyframe> keyframes;

    bool has_values() const { return !keyframes.empty(); }

    // Phobos Animatable<TValue>::Get(percentage).
    int get(double percentage) const
    {
        if (keyframes.empty()) return 0;
        if (keyframes.size() == 1 && keyframes[0].percentage == 0.0) return keyframes[0].value;

        auto it = std::lower_bound(keyframes.begin(), keyframes.end(), percentage,
            [](AnimKeyframe const &entry, double value) { return entry.percentage < value; });

        int match = 0;
        if (it != keyframes.begin()) {
            --it;
            match = it->value;
            auto next = it + 1;
            if (interpolate && next != keyframes.end()) {
                double span = next->percentage - it->percentage;
                if (span > 0.0) {
                    double progress = (percentage - it->percentage) / span;
                    double value = match + (next->value - match) * progress;
                    match = anim_clamp_translucency((int)value);
                }
            }
        }
        return match;
    }

    // Phobos Animatable<TValue>::Read: BASE.KeyframeN.Percentage / .Absolute /
    // .Value, BASE.Interpolation, BASE.ResetValues and the single BASE value
    // fallback. absolute_length is the anim's End (for .Absolute keyframes).
    void read(IniSource const &ini, std::string const &section, std::string const &base,
              int absolute_length = 0, bool require_parsed_fallback = false)
    {
        if (parse_bool(ini.read(section, base + ".ResetValues"), false)) keyframes.clear();

        for (size_t index = 0;; ++index) {
            std::string key = base + ".Keyframe" + std::to_string(index);
            std::string percentage_text = ini.read(section, key + ".Percentage");
            bool has_percentage = !percentage_text.empty();
            double percentage = has_percentage ? parse_double(percentage_text, -1.0) : -1.0;

            if (!has_percentage && index < keyframes.size() && keyframes[index].percentage >= 0.0)
                percentage = keyframes[index].percentage;

            bool use_non_absolute = true;
            if (absolute_length > 0) {
                std::string absolute_text = ini.read(section, key + ".Absolute");
                if (!absolute_text.empty() && absolute_text != "<none>") {
                    percentage = (double)parse_int(absolute_text, 0) / absolute_length;
                    use_non_absolute = false;
                }
            }

            if (use_non_absolute) {
                if (!has_percentage || percentage < 0.0) {
                    // Phobos keeps scanning past an existing malformed entry but
                    // stops once it reaches the end of the vector.
                    if (index < keyframes.size()) continue;
                    break;
                }
            }

            int value = parse_int(ini.read(section, key + ".Value"), 0);
            if (index < keyframes.size()) {
                keyframes[index].percentage = percentage;
                keyframes[index].value = value;
            } else {
                keyframes.push_back(AnimKeyframe{percentage, value});
            }
        }

        std::string interpolation = ini.read(section, base + ".Interpolation");
        if (!interpolation.empty()) interpolate = same_name(interpolation, "linear");

        if (keyframes.empty()) {
            std::string fallback = ini.read(section, base);
            if (!fallback.empty() || !require_parsed_fallback)
                keyframes.push_back(AnimKeyframe{0.0, parse_int(fallback, default_value)});
        }

        std::stable_sort(keyframes.begin(), keyframes.end(),
            [](AnimKeyframe const &a, AnimKeyframe const &b) { return a.percentage < b.percentage; });
    }
};

// Phobos AnimClass_DrawIt_Translucency's decision, without the blitter enum.
// `engine_level` is AnimClass::TranslucencyLevel (>= 15 skips drawing).
// Returns false when the animation must not be drawn; on true, *level is the
// translucency in percent (0/25/50/75) to OR into the blitter flags.
inline bool anim_translucency(int keyframe_level, bool has_keyframe, int engine_level, int *level)
{
    int result = 0;

    if (!has_keyframe || keyframe_level == 0) {
        if (engine_level) {
            if (engine_level > 15) return false;
            result = engine_level > 5 ? 50 : 25;
        }
    } else {
        if (engine_level >= 15) return false;
        result = keyframe_level;
    }

    if (level) *level = result;
    return true;
}

// ---------------------------------------------------------------------------
// Damage: Phobos AnimClass_AI_Damage
// ---------------------------------------------------------------------------
// The engine already accumulates Type->Damage in AnimClass::AI; Phobos adds
// Damage.Delay, Damage.ApplyOncePerLoop and fractional damage. Accum is used
// as a fraction carry in the first branch and as a tick counter in the last,
// exactly as Phobos reuses the engine's AnimClass::Accum.

struct AnimDamageStep {
    bool inert = false;
    int animation_value = 0;
    int damage_delay = 0;
    bool apply_once_per_loop = false;
    double base_damage = 0.0;
    bool is_terrain = false;
    double accum = 0.0;
};

struct AnimDamageResult {
    bool apply = false;
    int damage = 0;
    double accum = 0.0;
};

inline AnimDamageResult anim_damage_step(AnimDamageStep const &step)
{
    AnimDamageResult out;
    out.accum = step.accum;
    if (step.inert) return out;

    int const multiplier = step.is_terrain ? 5 : 1;
    bool const first_damage = step.animation_value == std::max(step.damage_delay - 1, 1);

    if (step.apply_once_per_loop) {
        if (!first_damage) return out;
        out.damage = (int)std::lround(step.base_damage) * multiplier;
    } else if (step.damage_delay <= 0 || step.base_damage < 1.0) {
        double total = multiplier * step.base_damage + out.accum;
        if (total < 1.0) {
            out.accum = total;
            return out;
        }
        out.damage = (int)std::lround(total);
        out.accum = total - out.damage;
    } else {
        out.accum += 1.0;
        if (out.accum < step.damage_delay) return out;
        out.damage = (int)std::lround(step.base_damage) * multiplier;
        out.accum = 0.0;
    }

    out.apply = out.damage > 0;
    return out;
}

// ---------------------------------------------------------------------------
// DestroyAnim index: Phobos AnimTypeExt::ProcessDestroyAnims
// ---------------------------------------------------------------------------
// With eight or more entries an even count maps the unit's facing onto the
// list; otherwise the first entry plays. DestroyAnim.Random picks uniformly
// (the caller supplies the one random number it drew).
inline int anim_destroy_index(int count, unsigned char facing, bool random_pick, int random_value)
{
    if (count <= 0) return -1;
    if (random_pick) return count == 1 ? 0 : random_value % count;
    int index = 0;
    if (count >= 8) {
        index = count - 1;
        if (count % 2 == 0) index = (int)(facing / 256.0 * index);
    }
    return index;
}

// ---------------------------------------------------------------------------
// ChangeAnimType: Phobos AnimExt::ChangeAnimType
// ---------------------------------------------------------------------------
// The image-derived End resolution (End == -1) mutates the type and stays in
// the glue; the caller passes the resolved values.

struct AnimTypeCycle {
    int start = 0;
    int end = 0;
    int loop_end = 0;
    int loop_count = 0;
    int rate = 0;
    int random_rate_min = 0;
    int random_rate_max = 0;
    bool reverse = false;
    bool normalized = false;
};

struct AnimTypeChangePlan {
    int rate = 0;
    int value = 0;
    bool reverse = false;
    bool reset_loops = false;
    int remaining_iterations = 0;
    int loop_end = 0;
};

inline AnimTypeChangePlan anim_change_type_plan(AnimTypeCycle const &old_type, AnimTypeCycle const &new_type,
                                                int old_value, bool reset_loops, bool restart,
                                                int random_rate, int normalized_rate)
{
    AnimTypeChangePlan plan;
    double const percent_through = old_type.end != 0 ? (double)old_value / old_type.end : 0.0;
    plan.loop_end = new_type.loop_end == -1 ? new_type.end : new_type.loop_end;
    plan.reverse = new_type.reverse;
    plan.reset_loops = reset_loops;
    if (reset_loops) plan.remaining_iterations = (unsigned char)new_type.loop_count;

    int rate = new_type.rate;
    if (new_type.random_rate_min != 0 || new_type.random_rate_max != 0) rate = random_rate;
    if (new_type.normalized) rate = normalized_rate;
    plan.rate = rate;
    plan.value = restart ? (new_type.reverse ? new_type.end : new_type.start)
                         : (int)(new_type.end * percent_through);
    return plan;
}

// ---------------------------------------------------------------------------
// Draw helpers
// ---------------------------------------------------------------------------

// Phobos AnimClass_DrawIt_AltPalette: AltPalette animations use the owner's
// colour scheme (index - 1), or a rules default, plus one shade when
// AltPalette.ApplyLighting is set.
inline int anim_alt_palette_scheme(bool has_owner, int owner_scheme_index, int default_scheme, bool apply_lighting)
{
    int index = has_owner ? owner_scheme_index - 1 : default_scheme;
    return index + (apply_lighting ? 1 : 0);
}

// Phobos AnimClass_DrawIt_Tiled_Interval / _Center.
inline int anim_tiled_interval(int engine_height, int extension_interval)
{
    return extension_interval > 0 ? extension_interval : engine_height;
}

inline int anim_tiled_center_offset(bool align_to_center, int height)
{
    return align_to_center ? 0 : height / 2;
}

// Phobos AnimClass_AI_Early's HideIfNoOre replacement: hidden while the cell's
// contained tiberium value is at or below the (absolute) threshold.
inline bool anim_hide_if_no_ore(int contained_tiberium_value, int threshold)
{
    int limit = threshold < 0 ? -threshold : threshold;
    return contained_tiberium_value <= limit;
}

// ---------------------------------------------------------------------------
// Fire animations: Phobos AnimExt::SpawnFireAnims helpers
// ---------------------------------------------------------------------------

// The i-th chance/distance, Phobos's "last defined entry applies to the rest".
inline double anim_list_value_at(std::vector<double> const &values, size_t index, double first, double rest)
{
    if (!values.empty()) return values[std::min(index, values.size() - 1)];
    return index == 0 ? first : rest;
}

// The i-th anim type: one random pick over the list, or the fallback.
inline int anim_pick_type(std::vector<int> const &types, int fallback, int random_index)
{
    if (types.size() > 1) return types[(size_t)(random_index < 0 ? 0 : random_index) % types.size()];
    if (types.size() == 1) return types[0];
    return fallback;
}

// Chances are fractions: the anim spawns when chance >= the drawn double.
inline bool anim_chance_hit(double chance, double random_double)
{
    return chance >= random_double;
}

// ---------------------------------------------------------------------------
// AnimType INI model
// ---------------------------------------------------------------------------
// Every key AnimTypeExt::LoadFromINIFile reads (and the CreateUnit parasitic
// sub-keys). Type references are kept as names: the host resolves them
// against the engine's type arrays. is_present marks Phobos Nullable<> keys.

struct AnimCreateUnitData {
    std::string type;
    int facing = 0;                       // DirType, 0..255
    bool inherit_facings = false;          // CreateUnit.InheritFacings
    bool inherit_turret_facings = false;
    bool random_facing = true;
    bool remap_anim = false;
    std::string mission;                  // CreateUnit.Mission
    std::string ai_mission;               // CreateUnit.AIMission
    OwnerHouseKind owner = OwnerHouseKind::Victim;
    bool require_owner = false;
    bool always_spawn_on_ground = false;
    bool spawn_parachuted_in_air = false;
    bool consider_pathfinding = false;
    std::vector<std::string> spawn_anim;
    int spawn_height = -1;
    bool present = false;
};

struct AnimTypeIni {
    std::string palette;                  // CustomPalette (Ares owns it when enabled)
    int x_draw_offset = 0;
    bool x_apply_bracket_width = false;
    bool x_invert_bracket_shift = false;
    int x_bracket_adjust = 0;
    int x_bracket_adjust_buildings = 0;
    bool x_bracket_adjust_buildings_present = false;
    bool y_apply_bracket_height = false;
    bool y_invert_bracket_shift = false;
    int y_bracket_adjust = 0;
    int y_bracket_adjust_buildings = 0;
    bool y_bracket_adjust_buildings_present = false;
    int hide_if_no_ore_threshold = 0;
    bool layer_use_object_layer = false;
    bool layer_use_object_layer_present = false;
    AttachedAnimPosition attached_position = AttachedAnimPosition::Default;
    std::string weapon;
    int damage_delay = 0;
    bool damage_dealt_by_invoker = false;
    bool damage_dealt_by_invoker_present = false;
    bool damage_apply_once_per_loop = false;
    bool damage_apply_firepower_mult = false;
    bool damage_apply_firepower_mult_present = false;
    bool explode_on_water = false;
    bool warhead_detonate = false;
    std::vector<std::string> wake_anim;
    std::vector<std::string> splash_anims;
    bool splash_anims_present = false;
    bool splash_anims_pick_random = false;
    std::string attached_system;
    bool alt_palette_apply_lighting = false;
    bool alt_palette_use_invoker_fallback = false;
    bool alt_palette_use_invoker_fallback_present = false;
    OwnerHouseKind make_infantry_owner = OwnerHouseKind::Victim;
    bool extra_shadow = true;
    int detached_report = -1;
    int visible_to = AffectedHouse_All;
    bool visible_to_consider_invoker_as_owner = false;
    bool restrict_visibility_if_cloaked = false;
    bool detach_on_cloak = true;
    AnimatableInt translucency;
    AnimatableInt translucency_cloaked;
    bool constrain_fire_anims_to_cell_spots = true;
    int fire_anim_disallowed_land_types = 0;
    bool fire_anim_disallowed_land_types_present = false;
    bool attach_fire_anims_to_parent = false;
    bool attach_fire_anims_to_parent_present = false;
    int small_fire_count = 0;
    bool small_fire_count_present = false;
    std::vector<std::string> small_fire_anims;
    std::vector<double> small_fire_chances;
    std::vector<double> small_fire_distances;
    int large_fire_count = 1;
    std::vector<std::string> large_fire_anims;
    std::vector<double> large_fire_chances;
    std::vector<double> large_fire_distances;
    bool crater_destroy_tiberium = false;
    bool crater_destroy_tiberium_present = false;
    bool theater_palette = false;
    bool theater_palette_present = false;
    int tiled_interval = 0;
    bool tiled_align_to_center = false;
    AnimCreateUnitData create_unit;
};

inline std::vector<double> anim_parse_double_list(std::string const &text)
{
    std::vector<double> values;
    for (std::string const &part : split_names(text)) values.push_back(parse_double(part, 0.0));
    return values;
}

// Reads one [AnimType] section (the art INI's section named after the type).
// end_frames is AnimTypeClass::End, used by the .Absolute keyframe form.
inline AnimTypeIni anim_type_read_ini(IniSource const &ini, std::string const &section, int end_frames)
{
    AnimTypeIni out;

    auto text = [&](char const *key) { return ini.read(section, key); };
    auto present = [&](char const *key) { std::string value = text(key); return !value.empty() && value != "<none>"; };
    auto read_int = [&](char const *key, int fallback) { return parse_int(text(key), fallback); };
    auto read_bool = [&](char const *key, bool fallback) { return parse_bool(text(key), fallback); };

    out.palette = text("CustomPalette");
    out.x_draw_offset = read_int("XDrawOffset", 0);
    out.x_apply_bracket_width = read_bool("XDrawOffset.ApplyBracketWidth", false);
    out.x_invert_bracket_shift = read_bool("XDrawOffset.InvertBracketShift", false);
    out.x_bracket_adjust = read_int("XDrawOffset.BracketAdjust", 0);
    out.x_bracket_adjust_buildings_present = present("XDrawOffset.BracketAdjust.Buildings");
    out.x_bracket_adjust_buildings = read_int("XDrawOffset.BracketAdjust.Buildings", 0);
    out.y_apply_bracket_height = read_bool("YDrawOffset.ApplyBracketHeight", false);
    out.y_invert_bracket_shift = read_bool("YDrawOffset.InvertBracketShift", false);
    out.y_bracket_adjust = read_int("YDrawOffset.BracketAdjust", 0);
    out.y_bracket_adjust_buildings_present = present("YDrawOffset.BracketAdjust.Buildings");
    out.y_bracket_adjust_buildings = read_int("YDrawOffset.BracketAdjust.Buildings", 0);
    out.hide_if_no_ore_threshold = read_int("HideIfNoOre.Threshold", 0);
    out.layer_use_object_layer_present = present("Layer.UseObjectLayer");
    out.layer_use_object_layer = read_bool("Layer.UseObjectLayer", false);
    parse_attached_anim_position(text("AttachedAnimPosition"), out.attached_position);
    out.weapon = text("Weapon");
    out.damage_delay = read_int("Damage.Delay", 0);
    out.damage_dealt_by_invoker_present = present("Damage.DealtByInvoker");
    out.damage_dealt_by_invoker = read_bool("Damage.DealtByInvoker", false);
    out.damage_apply_once_per_loop = read_bool("Damage.ApplyOncePerLoop", false);
    out.damage_apply_firepower_mult_present = present("Damage.ApplyFirepowerMult");
    out.damage_apply_firepower_mult = read_bool("Damage.ApplyFirepowerMult", false);
    out.explode_on_water = read_bool("ExplodeOnWater", false);
    out.warhead_detonate = read_bool("Warhead.Detonate", false);
    out.wake_anim = split_names(text("WakeAnim"));
    out.splash_anims_present = present("SplashAnims");
    out.splash_anims = split_names(text("SplashAnims"));
    out.splash_anims_pick_random = read_bool("SplashAnims.PickRandom", false);
    out.attached_system = text("AttachedSystem");
    out.alt_palette_apply_lighting = read_bool("AltPalette.ApplyLighting", false);
    out.alt_palette_use_invoker_fallback_present = present("AltPalette.UseInvokerFallback");
    out.alt_palette_use_invoker_fallback = read_bool("AltPalette.UseInvokerFallback", false);
    parse_owner_house_kind(text("MakeInfantryOwner"), out.make_infantry_owner);
    out.extra_shadow = read_bool("ExtraShadow", true);
    out.detached_report = read_int("DetachedReport", -1);
    parse_affected_house(text("VisibleTo"), out.visible_to);
    out.visible_to_consider_invoker_as_owner = read_bool("VisibleTo.ConsiderInvokerAsOwner", false);
    out.restrict_visibility_if_cloaked = read_bool("RestrictVisibilityIfCloaked", false);
    out.detach_on_cloak = read_bool("DetachOnCloak", true);
    out.translucency.read(ini, section, "Translucency", end_frames);
    out.translucency_cloaked.read(ini, section, "Translucency.Cloaked", end_frames, true);
    out.constrain_fire_anims_to_cell_spots = read_bool("ConstrainFireAnimsToCellSpots", true);
    out.fire_anim_disallowed_land_types_present = present("FireAnimDisallowedLandTypes");
    out.fire_anim_disallowed_land_types = read_int("FireAnimDisallowedLandTypes", 0);
    out.attach_fire_anims_to_parent_present = present("AttachFireAnimsToParent");
    out.attach_fire_anims_to_parent = read_bool("AttachFireAnimsToParent", false);
    out.small_fire_count_present = present("SmallFireCount");
    out.small_fire_count = read_int("SmallFireCount", 0);
    out.small_fire_anims = split_names(text("SmallFireAnims"));
    out.small_fire_chances = anim_parse_double_list(text("SmallFireChances"));
    out.small_fire_distances = anim_parse_double_list(text("SmallFireDistances"));
    out.large_fire_count = read_int("LargeFireCount", 1);
    out.large_fire_anims = split_names(text("LargeFireAnims"));
    out.large_fire_chances = anim_parse_double_list(text("LargeFireChances"));
    out.large_fire_distances = anim_parse_double_list(text("LargeFireDistances"));
    out.crater_destroy_tiberium_present = present("Crater.DestroyTiberium");
    out.crater_destroy_tiberium = read_bool("Crater.DestroyTiberium", false);
    out.theater_palette_present = present("TheaterPalette");
    out.theater_palette = read_bool("TheaterPalette", false);
    out.tiled_interval = read_int("Tiled.Interval", 0);
    out.tiled_align_to_center = read_bool("Tiled.AlignToCenter", false);

    // CreateUnit is the parasitic type: the type itself plus CreateUnit.* keys.
    out.create_unit.present = present("CreateUnit");
    out.create_unit.type = text("CreateUnit");
    out.create_unit.facing = read_int("CreateUnit.Facing", 0);
    out.create_unit.inherit_facings = read_bool("CreateUnit.InheritFacings", false);
    out.create_unit.inherit_turret_facings = read_bool("CreateUnit.InheritTurretFacings", false);
    out.create_unit.random_facing = read_bool("CreateUnit.RandomFacing", true);
    out.create_unit.remap_anim = read_bool("CreateUnit.RemapAnim", false);
    out.create_unit.mission = text("CreateUnit.Mission");
    out.create_unit.ai_mission = text("CreateUnit.AIMission");
    parse_owner_house_kind(text("CreateUnit.Owner"), out.create_unit.owner);
    out.create_unit.require_owner = read_bool("CreateUnit.RequireOwner", false);
    out.create_unit.always_spawn_on_ground = read_bool("CreateUnit.AlwaysSpawnOnGround", false);
    out.create_unit.spawn_parachuted_in_air = read_bool("CreateUnit.SpawnParachutedInAir", false);
    out.create_unit.consider_pathfinding = read_bool("CreateUnit.ConsiderPathfinding", false);
    out.create_unit.spawn_anim = split_names(text("CreateUnit.SpawnAnim"));
    out.create_unit.spawn_height = read_int("CreateUnit.SpawnHeight", -1);

    return out;
}

}  // namespace yr_ext
