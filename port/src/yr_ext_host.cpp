// SPDX-License-Identifier: GPL-3.0-or-later
// The extension layer's host side (batches B1-B7, PHOBOS-PORT-PLAN.md): the
// registries, the per-type data and the per-techno side tables, keyed by opaque
// engine pointers. The units reach it through ra2port/yr_ext_host.h (C); it is
// compiled in the host environment because the YR units define _WIN32 for the
// VC6 headers and libc++ does not compile in that configuration against bionic.
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "ra2port/yr_ext_host.h"
#include "ra2port/ext_activation.hpp"
#include "ra2port/parse_bool.hpp"
#include "yr_ext.hpp"
#include "yr_ext_ini_file.hpp"
#include "yr_ini_inherit.hpp"
#include "yr_ext_map.hpp"
#include "yr_ext_registry.hpp"
#include "yr_ext_save.hpp"
#include "yr_radsite.hpp"
#include "yr_radsite_save.hpp"
#include "yr_lasertrail.hpp"
#include "yr_aircraft.hpp"
#include "yr_parallel_queue.hpp"
#include "yr_aiext.hpp"
#include "yr_anim.hpp"
#include "yr_trajectory_engine.hpp"
#include "yr_warhead.hpp"
#include "yr_weapon.hpp"
#include "yr_ebolt.hpp"
#include "yr_bullet.hpp"
#include "yr_house.hpp"

namespace {

// The engine's INI through the units' callbacks, with the overlay file (the
// extension-only sections of RA2_NATIVE_EXT_INI) asked first.
class EngineIniSource : public yr_ext::IniSource {
public:
    EngineIniSource(yr_ext_read_fn read, yr_ext_entries_fn entries, void *context, yr_ext::IniSource const *overlay)
        : read_(read), entries_(entries), context_(context), overlay_(overlay) {}
    std::string read(std::string const &section, std::string const &key) const override
    {
        if (overlay_) {
            std::string value = overlay_->read(section, key);
            if (!value.empty()) return value;
        }
        char const *value = read_(context_, section.c_str(), key.c_str());
        return value ? value : std::string();
    }
    std::vector<std::string> entries(std::string const &section) const override
    {
        std::vector<std::string> names;
        entries_(context_, section.c_str(),
                 [](void *list, char const *name) -> char const * {
                     ((std::vector<std::string> *)list)->push_back(name ? name : "");
                     return name;
                 },
                 &names);
        if (overlay_)
            for (std::string const &name : overlay_->entries(section)) {
                bool seen = false;
                for (std::string const &had : names) if (had == name) seen = true;
                if (!seen) names.push_back(name);
            }
        return names;
    }

private:
    yr_ext_read_fn read_;
    yr_ext_entries_fn entries_;
    void *context_;
    yr_ext::IniSource const *overlay_;
};

// Apply section inheritance only in the extension configuration layer. The
// engine still reads its own rules normally, while every registered extension
// uses the same profile-resolved rules/overlay source.
class InheritedEngineIniSource : public yr_ext::IniSource {
public:
    InheritedEngineIniSource(yr_ext_read_fn read, yr_ext_entries_fn entries, void *context,
                             yr_ext::IniSource const *overlay)
        : base_(read, entries, context, overlay) {}
    std::string read(std::string const &section, std::string const &key) const override
    {
        if (to_lower_key(section) == "general") {
            return base_.read(section, key);
        }
        std::string lk = to_lower_key(key);
        for (std::string const &at : chain(section)) {
            CachedSection const &sec = raw_section(at);
            auto it = sec.kv.find(lk);
            if (it != sec.kv.end() && !it->second.empty()) return it->second;
        }
        return std::string();
    }
    std::vector<std::string> entries(std::string const &section) const override
    {
        if (to_lower_key(section) == "general") {
            return base_.entries(section);
        }
        std::vector<std::string> all;
        std::unordered_map<std::string, bool> seen;
        for (std::string const &at : chain(section)) {
            CachedSection const &sec = raw_section(at);
            for (std::string const &k : sec.order) {
                std::string lk = to_lower_key(k);
                if (lk == "$inherits") continue;
                if (seen.emplace(lk, true).second) all.push_back(k);
            }
        }
        return all;
    }

private:
    struct CachedSection {
        std::vector<std::string> order;
        std::unordered_map<std::string, std::string> kv;
    };

    static std::string to_lower_key(std::string const &s)
    {
        std::string out = s;
        for (char &ch : out) {
            ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        }
        return out;
    }

    CachedSection const &raw_section(std::string const &section) const
    {
        std::string ls = to_lower_key(section);
        auto it = raw_cache_.find(ls);
        if (it != raw_cache_.end()) return it->second;
        CachedSection &sec = raw_cache_[ls];
        std::vector<std::string> raw_keys = base_.entries(section);
        sec.order.reserve(raw_keys.size());
        sec.kv.reserve(raw_keys.size() * 2 + 1);
        for (std::string const &k : raw_keys) {
            sec.order.push_back(k);
            sec.kv[to_lower_key(k)] = base_.read(section, k);
        }
        return sec;
    }

    std::vector<std::string> const &chain(std::string const &section) const
    {
        std::string ls = to_lower_key(section);
        auto it = chain_cache_.find(ls);
        if (it != chain_cache_.end()) return it->second;
        std::vector<std::string> list;
        std::unordered_map<std::string, bool> visited;
        std::string at = section;
        while (!at.empty()) {
            std::string lat = to_lower_key(at);
            if (!visited.emplace(lat, true).second) break;
            list.push_back(at);
            CachedSection const &sec = raw_section(at);
            auto inh = sec.kv.find("$inherits");
            if (inh == sec.kv.end() || inh->second.empty()) break;
            at = inh->second;
        }
        auto ins = chain_cache_.emplace(ls, std::move(list));
        return ins.first->second;
    }

    EngineIniSource base_;
    mutable std::unordered_map<std::string, CachedSection> raw_cache_;
    mutable std::unordered_map<std::string, std::vector<std::string>> chain_cache_;
};

// The layer's state for this run (PLANTOMODS M0.2): an explicit configuration
// from the host wins; until one is made (test runs) the legacy
// RA2_NATIVE_EXTENSIONS variable is parsed strictly and an unknown value is
// off. No cached first read of the environment.
struct ActivationState {
    bool configured = false;
    bool enabled = false;
    bool log = false;
};

ActivationState &activation()
{
    static ActivationState state;
    return state;
}

bool env_bool(char const *name)
{
    char const *env = std::getenv(name);
    bool value = false;
    return env && ra2port::parse_bool(env, &value) && value;
}

bool ext_enabled()
{
    ActivationState const &state = activation();
    if (state.configured) return state.enabled;
    return env_bool("RA2_NATIVE_EXTENSIONS");
}

// The frequent diagnostics (every object created, every hit) are opt-in:
// RA2_NATIVE_EXT_LOG=on, or ext_configure's log flag. An unknown value is off.
bool ext_log_enabled()
{
    ActivationState const &state = activation();
    if (state.configured) return state.log;
    return env_bool("RA2_NATIVE_EXT_LOG");
}

// The overlay file, and the source of the current rules load (kept for the
// per-type caching that follows it).
yr_ext::IniFile &overlay()
{
    static yr_ext::IniFile file;
    return file;
}
std::unique_ptr<InheritedEngineIniSource> &rules_source()
{
    static std::unique_ptr<InheritedEngineIniSource> source;
    return source;
}

// The effects each techno type attaches on creation ([MTNK] AttachEffect.AttachTypes).
std::map<void const *, std::vector<yr_ext::AttachEffectType *>> &type_effects()
{
    static std::map<void const *, std::vector<yr_ext::AttachEffectType *>> all;
    return all;
}

// Ares inline AttachEffect.* defined directly on a warhead section (no AttachTypes).
std::map<void const *, yr_ext::AttachEffectType *> &ares_warhead_effects()
{
    static std::map<void const *, yr_ext::AttachEffectType *> all;
    return all;
}

int &ares_inline_type_count()
{
    static int count = 0;
    return count;
}

int &ares_inline_wh_count()
{
    static int count = 0;
    return count;
}

// The effects on each techno, keyed by the object's pointer and freed with it.
yr_ext::ExtMap<void *, yr_ext::AttachEffectList> &techno_effects()
{
    static yr_ext::ExtMap<void *, yr_ext::AttachEffectList> all;
    return all;
}

std::set<void *> &infantry_fire_once_skips()
{
    static std::set<void *> pending;
    return pending;
}

// The shield type each techno type names ([MTNK] ShieldType=).
std::map<void const *, yr_ext::ShieldType const *> &type_shields()
{
    static std::map<void const *, yr_ext::ShieldType const *> all;
    return all;
}

// Each techno type's Phobos InitialStrength= override (>0 when set).
std::map<void const *, int> &type_initial_strength()
{
    static std::map<void const *, int> all;
    return all;
}

// The techno types whose ImmuneToCrit= is on.
std::set<void const *> &type_crit_immune()
{
    static std::set<void const *> all;
    return all;
}

// Each warhead type's Versus values beyond the engine's armor types.
std::map<void const *, yr_ext::VersusTable> &warhead_versus()
{
    static std::map<void const *, yr_ext::VersusTable> all;
    return all;
}

// Each warhead type's Phobos combat extensions (Crit, Shield, AttachEffect).
std::map<void const *, yr_ext::WarheadExtData> &warhead_ext()
{
    static std::map<void const *, yr_ext::WarheadExtData> all;
    return all;
}

// How many armor types the engine has (the extension's start at this index).
int &engine_armor_count()
{
    static int count = 0;
    return count;
}

// Each techno's shield (points left, respawn timer), keyed by its pointer.
yr_ext::ExtMap<void *, yr_ext::Shield> &techno_shields()
{
    static yr_ext::ExtMap<void *, yr_ext::Shield> all;
    return all;
}

// The type each techno currently is, keyed by its pointer: an in-place type
// conversion is noticed at the next update, so the old type's own effects and
// shield do not stay on the new type (PLANTOMODS M1).
std::unordered_map<void *, void const *> &techno_types()
{
    static std::unordered_map<void *, void const *> all;
    return all;
}

// Each bullet type's parsed trajectory data ([120MM] Trajectory=...), keyed by
// the BulletTypeClass pointer (yr_trajectory_engine.hpp).
std::map<void const *, yr_ext::TrajectoryType> &bullet_trajectory_types()
{
    static std::map<void const *, yr_ext::TrajectoryType> all;
    return all;
}

// Each bullet type's extension data (Airburst, Splits, ...), keyed by the
// BulletTypeClass pointer (yr/glue/yr_bullet.hpp).
std::map<void const *, yr_ext::BulletExtData> &bullet_ext()
{
    static std::map<void const *, yr_ext::BulletExtData> all;
    return all;
}

// Each live bullet's guidance state, keyed by the BulletClass pointer. Erased
// with the bullet, before an in-place save load, and when the trajectory
// detonates: a reused address never inherits stale guidance.
yr_ext::ExtMap<void *, yr_ext::TrajectoryState> &bullet_trajectories()
{
    static yr_ext::ExtMap<void *, yr_ext::TrajectoryState> all;
    return all;
}

// ---- multi-type radiation fields (Phobos RadSite, first cut) -----------------------
// The type of each live RadSite, the per-cell (site, type, level) lists its
// three update phases maintain, and the weapon/RadType and warhead-name lookups
// the detonation and damage paths need. All keyed by engine pointers.
struct RadSiteState {
    int type = -1;
    void *house = nullptr;     // RadHasOwner: the firing house
    void *invoker = nullptr;   // RadHasInvoker: the firing techno
};

std::map<void *, RadSiteState> &rad_sites()
{
    static std::map<void *, RadSiteState> all;
    return all;
}

std::map<void *, std::vector<yr_ext::RadSiteLevel>> &rad_cells()
{
    static std::map<void *, std::vector<yr_ext::RadSiteLevel>> all;
    return all;
}

// The sites one base cell holds (Phobos's list per cell): the engine's own
// site first, then the extra ones a typed detonation made. Keyed by the
// CellClass pointer; the values are RadSiteClass pointers.
std::map<void *, std::vector<void *>> &rad_cell_sites()
{
    static std::map<void *, std::vector<void *>> all;
    return all;
}

// Each weapon type's RadType index ([120MM] RadType=...).
std::map<void const *, int> &weapon_rad_types()
{
    static std::map<void const *, int> all;
    return all;
}

// Each weapon type's extension data (LaserThickness, Burst.Delays, ...).
std::map<void const *, yr_ext::WeaponExtData> &weapon_ext()
{
    static std::map<void const *, yr_ext::WeaponExtData> all;
    return all;
}

yr_ext::RofRandomDelay &rules_rof_random_delay()
{
    static yr_ext::RofRandomDelay value{true, 0, 2};
    return value;
}

// Each AnimType's extension data (XDrawOffset), keyed by AnimTypeClass.
std::map<void const *, yr_ext::AnimTypeExtData> &anim_type_ext()
{
    static std::map<void const *, yr_ext::AnimTypeExtData> all;
    return all;
}

// Each TechnoType's aircraft extension data (CurleyShuffle), keyed by the
// TechnoTypeClass pointer (the aircraft type is one).
std::map<void const *, yr_ext::AircraftTypeExtData> &aircraft_ext()
{
    static std::map<void const *, yr_ext::AircraftTypeExtData> all;
    return all;
}

// Each unit type's harvester dump rate, keyed by the TechnoTypeClass pointer.
std::map<void const *, double> &unit_dump_rate()
{
    static std::map<void const *, double> all;
    return all;
}

// Each unit type's harvester load rate, keyed by the TechnoTypeClass pointer.
std::map<void const *, double> &unit_load_rate()
{
    static std::map<void const *, double> all;
    return all;
}

// Each house's producing factory per category (parallel AI queues), keyed by
// the HouseClass pointer.
std::map<void *, yr_ext::ParallelSlots> &house_parallel()
{
    static std::map<void *, yr_ext::ParallelSlots> all;
    return all;
}

std::map<void *, std::uint32_t> &house_stolen_techs()
{
    static std::map<void *, std::uint32_t> all;
    return all;
}

std::map<void *, int> &building_factory_origins()
{
    static std::map<void *, int> all;
    return all;
}

std::map<void *, std::uint32_t> &house_factory_plans()
{
    static std::map<void *, std::uint32_t> all;
    return all;
}

// Case-insensitive key comparator so mod INI lookups (Prerequisite.StolenTechs,
// SpyEffect.StolenTechIndex, etc.) match regardless of casing.
struct CaseInsensitiveLess {
    bool operator()(std::string const &a, std::string const &b) const
    {
        size_t n = a.size() < b.size() ? a.size() : b.size();
        for (size_t i = 0; i < n; ++i) {
            int ca = std::tolower((unsigned char)a[i]);
            int cb = std::tolower((unsigned char)b[i]);
            if (ca != cb) return ca < cb;
        }
        return a.size() < b.size();
    }
};

// Every INI value of each loaded type, keyed by the type pointer and the key
// name: the generic half of the class-A conversion (the seam dumps a section,
// the consumers parse what they need).
std::map<void *, std::map<std::string, std::string, CaseInsensitiveLess>> &ini_values()
{
    static std::map<void *, std::map<std::string, std::string, CaseInsensitiveLess>> all;
    return all;
}

// Only types with a factory origin policy need a walk over house buildings.
// Keep the two presence bits in sync with the raw INI, including empty keys.
std::unordered_map<void const *, unsigned> &factory_owner_keys()
{
    static std::unordered_map<void const *, unsigned> keys;
    return keys;
}

struct CachedBuildLimitGroup {
    yr_ext::BuildLimitGroupRule rule;
    bool content_if_any = false;
    bool not_buildable = false;
};

std::map<void const *, CachedBuildLimitGroup> &build_limit_groups()
{
    static std::map<void const *, CachedBuildLimitGroup> all;
    return all;
}

std::map<void const *, std::string> &cached_type_names()
{
    static std::map<void const *, std::string> all;
    return all;
}

std::map<std::string, std::vector<std::string>> &build_limit_upgrade_targets()
{
    static std::map<std::string, std::vector<std::string>> all;
    return all;
}

bool &build_limit_group_content_default_ref()
{
    static bool value = false;
    return value;
}

bool &build_limit_group_queue_default()
{
    static bool value = false;
    return value;
}

std::vector<int> build_limit_ints(std::string const &text)
{
    std::vector<std::string> const words = yr_ext::split_names(text);
    std::vector<int> values;
    values.reserve(words.size());
    for (std::string const &word : words) values.push_back(yr_ext::parse_int(word, 0));
    return values;
}

std::vector<std::string> const *build_limit_upgrade_targets_for(std::string const &name)
{
    for (auto const &entry : build_limit_upgrade_targets())
        if (yr_ext::same_name(entry.first, name)) return &entry.second;
    return nullptr;
}

// Each weapon type's EBolt data, and the live bolts' (keyed by the EBolt pointer).
std::map<void const *, yr_ext::EBoltExtData> &weapon_ebolt_ext()
{
    static std::map<void const *, yr_ext::EBoltExtData> all;
    return all;
}

std::map<void const *, yr_ext::EBoltExtData> &ebolt_ext()
{
    static std::map<void const *, yr_ext::EBoltExtData> all;
    return all;
}

// A techno's laser trails, keyed by its pointer (one per attached type).
std::map<void *, std::vector<yr_ext::LaserTrail>> &techno_trails()
{
    static std::map<void *, std::vector<yr_ext::LaserTrail>> all;
    return all;
}

// The AttachEffect animations the engine was told to create, per techno and
// type name, and the requests waiting for the glue to drain them (0 create,
// 1 remove).
std::map<void *, std::map<std::string, void *>> &anim_effects()
{
    static std::map<void *, std::map<std::string, void *>> all;
    return all;
}

struct PendingAnim {
    void *techno;
    int remove;
    std::string type;
    void *anim;
};

std::vector<PendingAnim> &pending_anims()
{
    static std::vector<PendingAnim> all;
    return all;
}

// Each warhead type's pointer by name, so a RadType's RadSiteWarhead resolves
// after the engine re-created its warheads ([WH] pointer -> name at the load).
std::map<std::string, void *> &warhead_pointers()
{
    static std::map<std::string, void *> all;
    return all;
}

// The RadType of a site, or null.
yr_ext::RadType const *site_rad_type(void *site)
{
    if (!site) return nullptr;
    auto found = rad_sites().find(site);
    if (found == rad_sites().end() || found->second.type < 0) return nullptr;
    yr_ext::Enumerable<yr_ext::RadType> const &types = yr_ext::registries().rad_types;
    return (size_t)found->second.type < types.size() ? &types.at((size_t)found->second.type) : nullptr;
}

void *find_warhead(std::string const &name)
{
    for (auto const &item : warhead_pointers())
        if (yr_ext::same_name(item.first, name)) return item.second;
    return nullptr;
}

// Applies a type's AttachEffect list and shield to the techno: used at creation
// and again after a conversion. An already-matching shield keeps its points; a
// different one starts full; a type with no shield has none.
void attach_type_state(void *techno, void const *type_key, char const *type_name)
{
    if (!type_key) return;
    if (auto type = type_effects().find(type_key); type != type_effects().end() && !type->second.empty()) {
        yr_ext::AttachEffectList &list = techno_effects().find_or_make(techno);
        for (yr_ext::AttachEffectType *effect : type->second) list.attach(effect);
        if (ext_log_enabled())
            std::fprintf(stderr, "ext: %s has %d attach effect(s) after type update\n",
                         type_name ? type_name : "?", list.count());
    }
    auto wanted = type_shields().find(type_key);
    yr_ext::Shield *at = techno_shields().find(techno);
    if (wanted == type_shields().end()) {
        if (at) techno_shields().erase(techno);
        return;
    }
    if (!at) {
        at = &techno_shields().find_or_make(techno);
        at->set(wanted->second);
        if (ext_log_enabled())
            std::fprintf(stderr, "ext: %s has shield %s (%d) after type update\n",
                         type_name ? type_name : "?", wanted->second->name.c_str(), at->current);
    } else if (at->type != wanted->second) {
        at->set(wanted->second);
        if (ext_log_enabled())
            std::fprintf(stderr, "ext: %s shield becomes %s (%d)\n",
                         type_name ? type_name : "?", wanted->second->name.c_str(), at->current);
    }
}

}  // namespace

namespace ra2port {

void ext_configure(bool enabled, bool log)
{
    ActivationState &state = activation();
    state.configured = true;
    state.enabled = enabled;
    state.log = log;
}

void ext_reset()
{
    // A full teardown, not only the activation flags: the next run starts from
    // nothing held over from the previous one (a mod switch, an engine restart).
    activation() = ActivationState{};
    rules_source().reset();
    type_effects().clear();
    ares_warhead_effects().clear();
    ares_inline_type_count() = 0;
    ares_inline_wh_count() = 0;
    type_shields().clear();
    type_initial_strength().clear();
    type_crit_immune().clear();
    warhead_versus().clear();
    warhead_ext().clear();
    techno_types().clear();
    techno_effects().clear();
    infantry_fire_once_skips().clear();
    bullet_trajectory_types().clear();
    bullet_ext().clear();
    bullet_trajectories().clear();
    // Every live techno's shield points into this registry: clear the objects
    // before the types they point at (a dangling Shield::type would be read on
    // the next damage or AI tick).
    techno_shields().clear();
    rad_cells().clear();
    rad_sites().clear();
    rad_cell_sites().clear();
    techno_trails().clear();
    anim_effects().clear();
    pending_anims().clear();
    weapon_rad_types().clear();
    weapon_ext().clear();
    rules_rof_random_delay() = yr_ext::RofRandomDelay{true, 0, 2};
    weapon_ebolt_ext().clear();
    ebolt_ext().clear();
    anim_type_ext().clear();
    aircraft_ext().clear();
    unit_dump_rate().clear();
    unit_load_rate().clear();
    house_parallel().clear();
    house_stolen_techs().clear();
    building_factory_origins().clear();
    house_factory_plans().clear();
    ini_values().clear();
    factory_owner_keys().clear();
    build_limit_groups().clear();
    cached_type_names().clear();
    build_limit_upgrade_targets().clear();
    build_limit_group_content_default_ref() = false;
    build_limit_group_queue_default() = false;
    warhead_pointers().clear();
    engine_armor_count() = 0;
    overlay().clear();
    yr_ext::registries().armor_types.clear();
    yr_ext::registries().attach_effects.clear();
    yr_ext::registries().shield_types.clear();
    yr_ext::registries().rad_types.clear();
    yr_ext::registries().laser_trails.clear();
    yr_ext::registries().rad_defaults = yr_ext::RadDefaults{};
}

bool ext_configured()
{
    return activation().configured;
}

}  // namespace ra2port

void yr_ext_load_rules(yr_ext_read_fn read, yr_ext_entries_fn entries,
                       yr_ext_armor_name_fn armor_name, int armor_count, void *context)
{
    if (!ext_enabled()) {
        build_limit_groups().clear();
        cached_type_names().clear();
        build_limit_upgrade_targets().clear();
        build_limit_group_content_default_ref() = false;
        build_limit_group_queue_default() = false;
        yr_ext_source_release();
        return;
    }
    // The registry's type objects persist across loads (a save load reads the
    // rules again), so the live per-techno tables stay valid; the per-type
    // caches are read again for each type below. Warheads are recreated by the
    // engine, so their cached tables go.
    type_effects().clear();
    ares_warhead_effects().clear();
    ares_inline_type_count() = 0;
    ares_inline_wh_count() = 0;
    type_shields().clear();
    type_initial_strength().clear();
    type_crit_immune().clear();
    warhead_versus().clear();
    warhead_ext().clear();
    bullet_trajectory_types().clear();
    bullet_ext().clear();
    weapon_rad_types().clear();
    weapon_ext().clear();
    rules_rof_random_delay() = yr_ext::RofRandomDelay{true, 0, 2};
    anim_type_ext().clear();
    aircraft_ext().clear();
    unit_dump_rate().clear();
    unit_load_rate().clear();
    house_parallel().clear();
    ini_values().clear();
    factory_owner_keys().clear();
    build_limit_groups().clear();
    cached_type_names().clear();
    build_limit_upgrade_targets().clear();
    build_limit_group_content_default_ref() = false;
    build_limit_group_queue_default() = false;
    weapon_ebolt_ext().clear();
    ebolt_ext().clear();
    // The engine re-creates its warheads for every load: the old pointers go.
    warhead_pointers().clear();
    engine_armor_count() = armor_count;
    overlay().clear();
    if (char const *path = std::getenv("RA2_NATIVE_EXT_INI")) {
        if (!overlay().load(path)) std::fprintf(stderr, "ext: cannot read %s\n", path);
    }
    rules_source() = std::make_unique<InheritedEngineIniSource>(read, entries, context,
                                                               overlay().empty() ? nullptr : &overlay());
    yr_ext::IniSource const &ini = *rules_source();
    build_limit_group_content_default_ref() = yr_ext::parse_bool(
        ini.read("General", "BuildLimitGroup.ContentIfAnyMatch"), false);
    build_limit_group_queue_default() = yr_ext::parse_bool(
        ini.read("General", "BuildLimitGroup.NotBuildableIfQueueMatch"), false);
    rules_rof_random_delay() = yr_ext::read_rof_random_delay(ini, "CombatDamage");
    if (!rules_rof_random_delay().present)
        rules_rof_random_delay() = yr_ext::RofRandomDelay{true, 0, 2};

    std::vector<std::string> engine_names;
    for (int i = 0; i < armor_count; ++i) {
        char const *name = armor_name(i);
        engine_names.push_back(name ? name : "");
    }
    int added = yr_ext::load_armor_types(ini, engine_names);
    yr_ext::load_attach_effects(ini);
    yr_ext::load_shield_types(ini);
    yr_ext::load_rad_types(ini);
    yr_ext::load_laser_trail_types(ini);

    // The registries as loaded: the counts and what the INI added (the device
    // test reads these lines).
    yr_ext::Enumerable<yr_ext::ArmorType> const &armor = yr_ext::registries().armor_types;
    std::fprintf(stderr, "ext: armor types %d (%d from [ArmorTypes]", (int)armor.size(), added);
    for (size_t i = engine_names.size(); i < armor.size(); ++i) {
        if (armor.at(i).has_default_percent) {
            std::fprintf(stderr, ", %s=%.0f%%", armor.at(i).name.c_str(),
                         armor.at(i).default_percent * 100.0);
        } else {
            std::fprintf(stderr, ", %s->%d", armor.at(i).name.c_str(),
                         armor.at(i).default_index);
        }
    }
    std::fprintf(stderr, ")\n");
    std::fprintf(stderr, "ext: attach effect types %d", (int)yr_ext::registries().attach_effects.size());
    for (size_t i = 0; i < yr_ext::registries().attach_effects.size(); ++i) {
        yr_ext::AttachEffectType const &type = yr_ext::registries().attach_effects.at(i);
        std::fprintf(stderr, "%s%s(%d frames, armor x%.2f)",
                     i ? ", " : " (", type.name.c_str(), type.duration, type.armor);
    }
    std::fprintf(stderr, ")\n");
    std::fprintf(stderr, "ext: shield types %d\n", (int)yr_ext::registries().shield_types.size());
    std::fprintf(stderr, "ext: radiation types %d", (int)yr_ext::registries().rad_types.size());
    for (size_t i = 0; i < yr_ext::registries().rad_types.size(); ++i) {
        yr_ext::RadType const &type = yr_ext::registries().rad_types.at(i);
        std::fprintf(stderr, "%s%s(max %d, factor %.2f)", i ? ", " : " (", type.name.c_str(),
                     type.level_max, type.level_factor);
    }
    std::fprintf(stderr, ")\n");
}

void yr_ext_reload_rad_types(void)
{
    if (!ext_enabled() || !rules_source()) return;
    yr_ext::load_rad_types(*rules_source());
    std::fprintf(stderr, "ext: radiation types %d", (int)yr_ext::registries().rad_types.size());
    for (size_t i = 0; i < yr_ext::registries().rad_types.size(); ++i) {
        yr_ext::RadType const &type = yr_ext::registries().rad_types.at(i);
        std::fprintf(stderr, "%s%s(max %d, factor %.2f)", i ? ", " : " (", type.name.c_str(),
                     type.level_max, type.level_factor);
    }
    std::fprintf(stderr, ")\n");
}

int yr_ext_has_rules_source(void)
{
    return rules_source() ? 1 : 0;
}

void yr_ext_cache_type(void const *type_key, char const *type_name)
{
    if (!type_key || !type_name || !rules_source()) return;
    cached_type_names()[type_key] = type_name;
    std::vector<std::string> power_up_targets = yr_ext::split_names(
        rules_source()->read(type_name, "PowersUp.Buildings"));
    if (power_up_targets.empty()) {
        for (auto it = build_limit_upgrade_targets().begin(); it != build_limit_upgrade_targets().end();) {
            if (yr_ext::same_name(it->first, type_name)) it = build_limit_upgrade_targets().erase(it);
            else ++it;
        }
    } else {
        build_limit_upgrade_targets()[type_name] = std::move(power_up_targets);
    }

    yr_ext::BuildLimitGroupRule group_rule;
    group_rule.types = yr_ext::split_names(
        rules_source()->read(type_name, "BuildLimitGroup.Types"));
    if (group_rule.types.empty()) {
        build_limit_groups().erase(type_key);
    } else {
        group_rule.nums = build_limit_ints(
            rules_source()->read(type_name, "BuildLimitGroup.Nums"));
        group_rule.factor = yr_ext::parse_int(
            rules_source()->read(type_name, "BuildLimitGroup.Factor"), 1);
        group_rule.extra_limit_types = yr_ext::split_names(
            rules_source()->read(type_name, "BuildLimitGroup.ExtraLimit.Types"));
        group_rule.extra_limit_nums = build_limit_ints(
            rules_source()->read(type_name, "BuildLimitGroup.ExtraLimit.Nums"));
        group_rule.extra_limit_max_count = build_limit_ints(
            rules_source()->read(type_name, "BuildLimitGroup.ExtraLimit.MaxCount"));
        int const extra_max = yr_ext::parse_int(
            rules_source()->read(type_name, "BuildLimitGroup.ExtraLimit.MaxNum"), 0);
        group_rule.extra_limit_max_num = extra_max > 0 ? extra_max : -1;
        group_rule.type_factors.reserve(group_rule.types.size());
        for (std::string const &name : group_rule.types)
            group_rule.type_factors.push_back(yr_ext::parse_int(
                rules_source()->read(name, "BuildLimitGroup.Factor"), 1));

        CachedBuildLimitGroup cached;
        cached.rule = std::move(group_rule);
        std::string content = rules_source()->read(type_name, "BuildLimitGroup.ContentIfAnyMatch");
        std::string not_buildable = rules_source()->read(type_name, "BuildLimitGroup.NotBuildableIfQueueMatch");
        cached.content_if_any = content.empty()
            ? build_limit_group_content_default_ref()
            : yr_ext::parse_bool(content, build_limit_group_content_default_ref());
        cached.not_buildable = not_buildable.empty()
            ? build_limit_group_queue_default()
            : yr_ext::parse_bool(not_buildable, build_limit_group_queue_default());
        build_limit_groups()[type_key] = std::move(cached);
    }

    std::vector<yr_ext::AttachEffectType *> list;
    for (std::string const &name : yr_ext::split_names(rules_source()->read(type_name, "AttachEffect.AttachTypes"))) {
        if (yr_ext::AttachEffectType *at = yr_ext::registries().attach_effects.find(name)) {
            list.push_back(at);
        } else {
            std::fprintf(stderr, "ext: %s attaches unknown effect %s\n", type_name, name.c_str());
        }
    }
    if (list.empty()) {
        yr_ext::AttachEffectType parsed;
        if (yr_ext::read_ares_inline_attach_effect(*rules_source(), type_name, parsed)) {
            std::string syn = std::string("__ares_tt_") + type_name;
            yr_ext::AttachEffectType &slot = yr_ext::registries().attach_effects.find_or_create(syn);
            parsed.name = syn;
            slot = std::move(parsed);
            list.push_back(&slot);
            ++ares_inline_type_count();
        }
    }
    if (!list.empty()) type_effects()[type_key] = std::move(list);
    std::string shield_name = rules_source()->read(type_name, "ShieldType");
    if (yr_ext::ShieldType const *shield = yr_ext::registries().shield_types.find(shield_name)) {
        type_shields()[type_key] = shield;
    }
    std::string curley = rules_source()->read(type_name, "CurleyShuffle");
    if (!curley.empty()) aircraft_ext()[type_key] = yr_ext::aircraft_ext_from_strings(curley);
    std::string dump_rate = rules_source()->read(type_name, "HarvesterDumpRate");
    if (!dump_rate.empty()) unit_dump_rate()[type_key] = yr_ext::parse_double(dump_rate, 0.0);
    std::string load_rate = rules_source()->read(type_name, "HarvesterLoadRate");
    if (!load_rate.empty()) unit_load_rate()[type_key] = yr_ext::parse_double(load_rate, 0.0);
    int init_hp = yr_ext::parse_int(rules_source()->read(type_name, "InitialStrength"), 0);
    if (init_hp > 0) type_initial_strength()[type_key] = init_hp;
    if (yr_ext::parse_bool(rules_source()->read(type_name, "ImmuneToCrit"), false))
        type_crit_immune().insert(type_key);
}

void yr_ext_cache_warhead_ex(void const *warhead_key, char const *warhead_name,
                             double const *verses, int verse_count)
{
    if (!warhead_key || !warhead_name || !rules_source()) return;
    yr_ext::load_versus(*rules_source(), warhead_name, warhead_versus()[warhead_key],
                        verses, verse_count);
    yr_ext::WarheadExtData ext;
    yr_ext::load_warhead_ext(*rules_source(), warhead_name, ext);
    if (ext.attach_effects.empty()) {
        yr_ext::AttachEffectType parsed;
        if (yr_ext::read_ares_inline_attach_effect(*rules_source(), warhead_name, parsed)) {
            std::string syn = std::string("__ares_wh_") + warhead_name;
            yr_ext::AttachEffectType &slot = yr_ext::registries().attach_effects.find_or_create(syn);
            parsed.name = syn;
            slot = std::move(parsed);
            ares_warhead_effects()[warhead_key] = &slot;
            ++ares_inline_wh_count();
        }
    }
    if (ext.has_any()) warhead_ext()[warhead_key] = std::move(ext);
    // A RadType names its site warhead by name; the engine may re-create it.
    warhead_pointers()[warhead_name] = const_cast<void *>(warhead_key);
}

void yr_ext_cache_warhead(void const *warhead_key, char const *warhead_name)
{
    yr_ext_cache_warhead_ex(warhead_key, warhead_name, nullptr, 0);
}

int yr_ext_build_limit_group(void const *type_key, void *context,
                             yr_ext_build_limit_owned_fn owned,
                             yr_ext_build_limit_queued_fn queued,
                             yr_ext_build_limit_remove_fn remove_queue,
                             int include_queued, int *handled)
{
    if (handled) *handled = 0;
    if (!ext_enabled() || !type_key) return 0;
    auto cached = build_limit_groups().find(type_key);
    if (cached == build_limit_groups().end()) return 0;
    if (!owned || !queued) {
        std::fprintf(stderr, "ext: build limit masked for configured type: missing count adapter\n");
        return 0;
    }

    bool unsupported = false;
    auto owned_count = [&](std::string const &name, bool include_deploy) {
        std::vector<std::string> const *targets = build_limit_upgrade_targets_for(name);
        std::vector<char const *> target_names;
        if (targets) {
            target_names.reserve(targets->size());
            for (std::string const &target : *targets) target_names.push_back(target.c_str());
        }
        int supported = 1;
        int const result = owned(context, name.c_str(), include_deploy ? 1 : 0,
                                 target_names.empty() ? nullptr : target_names.data(),
                                 (int)target_names.size(), &supported);
        if (!supported) {
            unsupported = true;
            std::fprintf(stderr, "ext: build limit masked for %s: owned count unavailable for %s\n",
                         cached_type_names()[type_key].c_str(), name.c_str());
            return 0;
        }
        return result;
    };

    std::vector<std::string> queued_types;
    if (include_queued) {
        for (std::string const &name : cached->second.rule.types) {
            int supported = 1;
            int const count = queued(context, name.c_str(), &supported);
            if (!supported) {
                unsupported = true;
                std::fprintf(stderr, "ext: build limit masked: queue state unavailable for %s\n", name.c_str());
            } else if (count > 0) {
                queued_types.push_back(name);
            }
        }
    }
    if (unsupported) return 0;

    auto type_name = cached_type_names().find(type_key);
    if (type_name == cached_type_names().end() || type_name->second.empty()) {
        std::fprintf(stderr, "ext: build limit masked: candidate type name was not cached\n");
        return 0;
    }
    std::string const &item_name = type_name->second;

    yr_ext::BuildLimitDecision const decision = yr_ext::build_limit_decision_ex(
        cached->second.rule, item_name, owned_count, queued_types, include_queued != 0,
        cached->second.content_if_any, cached->second.not_buildable);
    if (unsupported) return 0;
    if (decision.queue_removal != yr_ext::BuildLimitQueueRemoval::None) {
        int const count = decision.queue_removal == yr_ext::BuildLimitQueueRemoval::AllMatchingItem
            ? -1 : decision.queue_removal_count;
        if (count != 0 && (!remove_queue || !remove_queue(context, item_name.c_str(), count))) {
            std::fprintf(stderr, "ext: build limit masked for %s: production queue removal failed\n",
                         item_name.c_str());
            return 0;
        }
    }
    if (handled) *handled = 1;
    return decision.result == yr_ext::CanBuild::Buildable ? 1 : -1;
}

void yr_ext_build_limit_add_powerup_target(void const *type_key, char const *target_name)
{
    if (!ext_enabled() || !type_key || !target_name || !*target_name) return;
    auto type = cached_type_names().find(type_key);
    if (type == cached_type_names().end()) return;
    std::vector<std::string> &targets = build_limit_upgrade_targets()[type->second];
    for (std::string const &target : targets)
        if (yr_ext::same_name(target, target_name)) return;
    targets.push_back(target_name);
}

int yr_ext_armor_index(char const *name)
{
    if (!ext_enabled() || !name) return -1;
    yr_ext::Enumerable<yr_ext::ArmorType> const &armor = yr_ext::registries().armor_types;
    for (size_t i = 0; i < armor.size(); ++i)
        if (yr_ext::same_name(armor.at(i).name, name))
            return (int)i >= engine_armor_count() ? (int)i : -1;
    return -1;
}

double yr_ext_warhead_versus(void const *warhead, int armor)
{
    if (!ext_enabled()) return 1.0;
    auto found = warhead_versus().find(warhead);
    return found == warhead_versus().end() ? 1.0 : found->second.at(armor);
}

int yr_ext_warhead_versus_cached(void const *warhead, int armor, double *out)
{
    if (!ext_enabled() || !warhead || !out) return 0;
    auto found = warhead_versus().find(warhead);
    if (found == warhead_versus().end()) return 0;
    *out = found->second.at(armor);
    return 1;
}

int yr_ext_warhead_versus_flag(void const *warhead, int armor, int which)
{
    if (!ext_enabled() || !warhead) return -1;
    auto found = warhead_versus().find(warhead);
    return found == warhead_versus().end() ? -1 : found->second.explicit_flag_at(armor, which);
}

void yr_ext_source_release(void)
{
    if (ares_inline_type_count() > 0 || ares_inline_wh_count() > 0) {
        std::fprintf(stderr, "ext: ares inline attach effects (%d types, %d warheads)\n",
                     ares_inline_type_count(), ares_inline_wh_count());
    }
    rules_source().reset();
}

void yr_ext_warhead_apply_ares_effects(void *techno, void const *warhead_key)
{
    void sync_anim_effects(void *techno);
    if (!ext_enabled() || !techno || !warhead_key) return;
    auto it = ares_warhead_effects().find(warhead_key);
    if (it == ares_warhead_effects().end() || !it->second) return;
    techno_effects().find_or_make(techno).attach(it->second, it->second->duration);
    sync_anim_effects(techno);
}

void yr_ext_techno_init(void *techno, void const *type_key, char const *type_name)
{
    if (!ext_enabled() || !techno) return;
    techno_types()[techno] = type_key;
    attach_type_state(techno, type_key, type_name);
}

// The anims the AttachEffect list asks for, reconciled with what the engine was
// told to create: a new name is a create request, a name the list no longer has
// is a remove request. The glue drains the queue after the call.
void sync_anim_effects(void *techno)
{
    std::map<std::string, int> present;
    if (yr_ext::AttachEffectList *list = techno_effects().find(techno)) {
        for (std::string const &name : yr_ext::effect_animations(*list)) present[name] = 1;
    }
    // Avoid allocating and immediately freeing an empty tree node for every
    // unrelated unit each tick while any unit has an active effect.
    if (present.empty() && !anim_effects().count(techno)) return;
    std::map<std::string, void *> &tracked = anim_effects()[techno];
    for (auto it = tracked.begin(); it != tracked.end();) {
        if (present.find(it->first) == present.end()) {
            pending_anims().push_back(PendingAnim{techno, 1, it->first, it->second});
            it = tracked.erase(it);
        } else {
            ++it;
        }
    }
    for (auto const &entry : present)
        if (tracked.find(entry.first) == tracked.end()) {
            pending_anims().push_back(PendingAnim{techno, 0, entry.first, nullptr});
            tracked[entry.first] = nullptr;
        }
    if (tracked.empty()) anim_effects().erase(techno);
}

int yr_ext_techno_discard(void *techno, int moving, int harvesting, int selling, int undeploying,
                          int draining, int has_target, int distance, int weapon_range,
                          int ammo, double health_ratio, char const *land_type, char const *mission,
                          int controlled_by_human, int is_infantry, char const *sequence,
                          int invoker_died, int owner_changed)
{
    if (!ext_enabled() || !techno || techno_effects().empty()) return 0;
    yr_ext::AttachEffectList *list = techno_effects().find(techno);
    if (!list) return 0;
    yr_ext::DiscardContext context;
    context.moving = moving != 0;
    context.harvesting = harvesting != 0;
    context.selling = selling != 0;
    context.undeploying = undeploying != 0;
    context.draining = draining != 0;
    context.has_target = has_target != 0;
    context.distance = distance;
    context.weapon_range = weapon_range;
    context.ammo = ammo;
    context.health_ratio = health_ratio;
    context.land_type = land_type ? land_type : "";
    context.mission = mission ? mission : "";
    context.controlled_by_human = controlled_by_human != 0;
    context.is_infantry = is_infantry != 0;
    context.sequence = sequence ? sequence : "";
    context.invoker_died = invoker_died != 0;
    context.owner_changed = owner_changed != 0;
    int removed = list->discard(context);
    if (list->count() == 0) techno_effects().erase(techno);
    return removed;
}

int yr_ext_techno_discard_on_entry(void *techno)
{
    if (!ext_enabled() || !techno || techno_effects().empty()) return 0;
    yr_ext::AttachEffectList *list = techno_effects().find(techno);
    if (!list) return 0;
    int removed = list->discard_on_entry();
    if (list->count() == 0) techno_effects().erase(techno);
    if (removed > 0) sync_anim_effects(techno);
    return removed;
}

int yr_ext_techno_has_effects(void *techno)
{
    return ext_enabled() && techno && !techno_effects().empty() && techno_effects().find(techno);
}

void yr_ext_techno_ai(void *techno, void const *type_key, char const *type_name)
{
    if (!ext_enabled() || !techno) return;
    // An in-place conversion (Ares's Convert.Water/Land, a Phobos
    // transformation) keeps the pointer but changes the type: the old type's
    // own effects and shield go, the new type's come on once (PLANTOMODS M1).
    auto known = techno_types().find(techno);
    if (known == techno_types().end() || known->second != type_key) {
        if (known != techno_types().end()) {
            if (auto old = type_effects().find(known->second); old != type_effects().end()) {
                if (yr_ext::AttachEffectList *list = techno_effects().find(techno)) {
                    for (yr_ext::AttachEffectType *effect : old->second) list->remove_type(effect);
                    if (list->count() == 0) techno_effects().erase(techno);
                    if (ext_log_enabled())
                        std::fprintf(stderr, "ext: %s converted from another type\n",
                                     type_name ? type_name : "?");
                }
            }
        }
        techno_types()[techno] = type_key;
        attach_type_state(techno, type_key, type_name);
    }
    if (!techno_effects().empty()) {
        if (yr_ext::AttachEffectList *list = techno_effects().find(techno)) {
            int before = list->count();
            list->update();
            if (list->count() != before && ext_log_enabled()) {
                std::fprintf(stderr, "ext: %s has %d attach effect(s)\n",
                             type_name ? type_name : "?", list->count());
            }
            if (list->count() == 0) techno_effects().erase(techno);
        }
    }
    if (!techno_shields().empty()) {
        if (yr_ext::Shield *shield = techno_shields().find(techno)) {
            int before = shield->current;
            shield->update();
            if (shield->current != before && ext_log_enabled()) {
                std::fprintf(stderr, "ext: %s shield %s %d -> %d\n",
                             type_name ? type_name : "?", shield->type ? shield->type->name.c_str() : "?", before, shield->current);
            }
        }
    }
    if (!techno_effects().empty() || !anim_effects().empty()) sync_anim_effects(techno);
}

int yr_ext_warhead_has_crit(void const *warhead)
{
    if (!ext_enabled() || !warhead) return 0;
    auto found = warhead_ext().find(warhead);
    return (found != warhead_ext().end() && found->second.crit_chance > 0.0 && found->second.crit_extra_damage != 0) ? 1 : 0;
}

int yr_ext_warhead_allow_zero_damage(void const *warhead)
{
    if (!ext_enabled() || !warhead || warhead_ext().empty()) return 0;
    auto found = warhead_ext().find(warhead);
    return (found != warhead_ext().end() && found->second.allow_zero_damage) ? 1 : 0;
}

int yr_ext_warhead_cell_spread_max_affect(void const *warhead)
{
    if (!ext_enabled() || !warhead || warhead_ext().empty()) return -1;
    auto found = warhead_ext().find(warhead);
    return (found != warhead_ext().end() && found->second.cell_spread_max_affect > 0)
        ? found->second.cell_spread_max_affect : -1;
}

int yr_ext_warhead_crit_affects(void const *warhead, int rtti_kind)
{
    if (!ext_enabled() || !warhead) return 1;
    auto found = warhead_ext().find(warhead);
    if (found == warhead_ext().end()) return 1;
    switch (rtti_kind) {
    case 0: return found->second.crit_affects_infantry ? 1 : 0;
    case 1: return found->second.crit_affects_unit ? 1 : 0;
    case 2: return found->second.crit_affects_building ? 1 : 0;
    case 3: return found->second.crit_affects_aircraft ? 1 : 0;
    default: return 1;
    }
}

int yr_ext_warhead_affects_house(void const *warhead, int is_owner, int is_ally)
{
    if (!ext_enabled() || !warhead) return 1;
    auto found = warhead_ext().find(warhead);
    if (found == warhead_ext().end()) return 1;
    if (is_owner && !found->second.affects_owner) return 0;
    if (!is_ally && !found->second.affects_enemies) return 0;
    return 1;
}

int yr_ext_warhead_nonprovocative(void const *warhead)
{
    if (!ext_enabled() || !warhead) return 0;
    auto found = warhead_ext().find(warhead);
    return (found != warhead_ext().end() && found->second.nonprovocative) ? 1 : 0;
}

int yr_ext_warhead_transact_money(void const *warhead)
{
    if (!ext_enabled() || !warhead) return 0;
    auto found = warhead_ext().find(warhead);
    return found != warhead_ext().end() ? found->second.transact_money : 0;
}

int yr_ext_warhead_can_affect_target(void const *warhead, double health_frac, int in_air, int is_neutral)
{
    if (!ext_enabled() || !warhead) return 1;
    auto found = warhead_ext().find(warhead);
    if (found == warhead_ext().end()) return 1;
    yr_ext::WarheadExtData const &d = found->second;
    if (is_neutral && !d.affects_neutral) return 0;
    if (in_air && !d.affects_air) return 0;
    if (!in_air && !d.affects_ground) return 0;
    if (health_frac < d.affects_above_percent || health_frac > d.affects_below_percent) return 0;
    return 1;
}

double yr_ext_warhead_house_damage_mult(void const *warhead, int is_owner, int is_ally, int is_enemy, int is_berzerk)
{
    if (!ext_enabled() || !warhead) return 1.0;
    auto found = warhead_ext().find(warhead);
    if (found == warhead_ext().end()) return 1.0;
    return yr_ext::house_damage_multiplier(found->second, is_owner != 0, is_ally != 0, is_enemy != 0, is_berzerk != 0);
}

int yr_ext_warhead_hit_flags(void const *warhead)
{
    if (!ext_enabled() || !warhead) return 0;
    auto found = warhead_ext().find(warhead);
    if (found == warhead_ext().end()) return 0;
    yr_ext::WarheadExtData const &d = found->second;
    int flags = 0;
    if (d.remove_disguise) flags |= 1;
    if (d.remove_mind_control) flags |= 2;
    if (d.has_decloak_damaged_targets && d.decloak_damaged_targets) flags |= 4;
    if (d.penetrates_iron_curtain) flags |= 8;
    if (d.penetrates_force_shield) flags |= 16;
    return flags;
}

int yr_ext_warhead_return_info(void const *warhead, char *name_out, int name_cap, int *damage_out, double *chance_out)
{
    if (!ext_enabled() || !warhead) return 0;
    auto found = warhead_ext().find(warhead);
    if (found == warhead_ext().end() || found->second.return_warhead.empty()) return 0;
    if (name_out && name_cap > 0) {
        std::snprintf(name_out, (size_t)name_cap, "%s", found->second.return_warhead.c_str());
    }
    if (damage_out) *damage_out = found->second.return_warhead_damage;
    if (chance_out) *chance_out = found->second.return_warhead_chance;
    return 1;
}

int yr_ext_warhead_reveal_gap(void const *warhead, int *reveal_out, int *gap_out)
{
    if (!ext_enabled() || !warhead) return 0;
    auto found = warhead_ext().find(warhead);
    if (found == warhead_ext().end()) return 0;
    if (reveal_out) *reveal_out = found->second.reveal;
    if (gap_out) *gap_out = found->second.create_gap;
    return (found->second.reveal > 0 || found->second.create_gap > 0) ? 1 : 0;
}

int yr_ext_type_initial_strength(void const *type_key)
{
    if (!ext_enabled() || !type_key) return 0;
    auto found = type_initial_strength().find(type_key);
    return found != type_initial_strength().end() ? found->second : 0;
}

int yr_ext_techno_damage_ex(void *techno, void *source, void const *warhead, int damage, int crit_roll)
{
    if (!ext_enabled() || damage <= 0) return damage;
    yr_ext::WarheadExtData const *wh = nullptr;
    if (warhead) {
        auto found = warhead_ext().find(warhead);
        if (found != warhead_ext().end()) wh = &found->second;
    }

    // 1. The attacker's firepower first (an AttachEffect on the firing techno).
    if (source) {
        if (yr_ext::AttachEffectList *attacker = techno_effects().find(source)) {
            double firepower = attacker->firepower();
            if (firepower != 1.0) {
                int scaled = (int)(damage * firepower);
                if (scaled < 0) scaled = 0;
                if (ext_log_enabled()) std::fprintf(stderr, "ext: firepower x%.2f: %d -> %d\n", firepower, damage, scaled);
                damage = scaled;
            }
        }
    }

    // 2. Warhead critical hit (unless blocked by an active ImmuneToCrit shield
    // or the target type's own ImmuneToCrit).
    yr_ext::Shield *shield = techno_shields().find(techno);
    bool shield_active = shield && shield->active();
    bool crit_immune = false;
    if (auto type = techno_types().find(techno); type != techno_types().end())
        crit_immune = type_crit_immune().count(type->second) != 0;
    if (wh && wh->crit_chance > 0.0 && wh->crit_extra_damage != 0) {
        bool blocked = crit_immune || (shield_active && shield->type && shield->type->immune_to_crit);
        int threshold = (int)(wh->crit_chance * 10000.0 + 0.5);
        if (!blocked && crit_roll >= 0 && crit_roll < threshold) {
            damage += wh->crit_extra_damage;
            if (damage < 0) damage = 0;
            if (ext_log_enabled())
                std::fprintf(stderr, "ext: crit +%d -> %d\n", wh->crit_extra_damage, damage);
        }
    }

    // 3. Shield interception: Shield.Break breaks an active shield; Shield.Penetrate bypasses it.
    if (shield_active) {
        if (wh && wh->shield_break) {
            shield->break_shield();
            shield_active = false;
            if (!shield->type->break_anim.empty())
                pending_anims().push_back(PendingAnim{techno, 2, shield->type->break_anim, nullptr});
            if (ext_log_enabled()) std::fprintf(stderr, "ext: warhead broke shield %s\n", shield->type->name.c_str());
        } else if (!wh || !wh->shield_penetrate) {
            int before = shield->current;
            int left = shield->absorb(damage);
            // The shield's own animations: the break when it emptied, else the
            // hit when it took anything (Phobos ShieldClass::BreakShield/HitAnim).
            if (shield->current <= 0 && before > 0) {
                if (!shield->type->break_anim.empty())
                    pending_anims().push_back(PendingAnim{techno, 2, shield->type->break_anim, nullptr});
            } else if (left < damage) {
                if (!shield->type->hit_anim.empty())
                    pending_anims().push_back(PendingAnim{techno, 2, shield->type->hit_anim, nullptr});
            }
            if (ext_log_enabled())
                std::fprintf(stderr, "ext: shield %s absorbed %d: %d hp left, %d through\n",
                             shield->type->name.c_str(), damage - left, shield->current, left);
            damage = left;
            if (damage <= 0) return 0;
        }
    }

    // 4. Target AttachEffect armor multipliers.
    if (yr_ext::AttachEffectList *list = techno_effects().find(techno)) {
        double armor = list->armor();
        if (armor != 1.0) {
            int scaled = (int)(damage * armor);
            if (scaled < 0) scaled = 0;
            if (ext_log_enabled()) std::fprintf(stderr, "ext: armor x%.2f: %d -> %d\n", armor, damage, scaled);
            damage = scaled;
        }
    }

    // 5. Warhead AttachEffect removal and attachment on hit.
    if (wh && techno) {
        if (!wh->remove_effects.empty() || !wh->remove_groups.empty()) {
            if (yr_ext::AttachEffectList *list = techno_effects().find(techno)) {
                for (std::string const &name : wh->remove_effects) {
                    if (yr_ext::AttachEffectType *at = yr_ext::registries().attach_effects.find(name))
                        list->remove_type(at);
                }
                for (int group : wh->remove_groups) list->remove_group(group);
                if (list->count() == 0) techno_effects().erase(techno);
            }
        }
        if (!wh->attach_effects.empty()) {
            yr_ext::AttachEffectList *list = nullptr;
            for (size_t i = 0; i < wh->attach_effects.size(); ++i) {
                std::string const &name = wh->attach_effects[i];
                if (yr_ext::AttachEffectType *at = yr_ext::registries().attach_effects.find(name)) {
                    if (!list) list = &techno_effects().find_or_make(techno);
                    int duration = wh->attach_duration;
                    if (i < wh->attach_duration_overrides.size())
                        duration = wh->attach_duration_overrides[i];
                    list->attach(at, duration);
                }
            }
        }
    }

    return damage;
}

int yr_ext_techno_damage(void *techno, void *source, int damage)
{
    return yr_ext_techno_damage_ex(techno, source, nullptr, damage, 10000);
}

void yr_ext_techno_destroy(void *techno)
{
    if (!techno) return;
    infantry_fire_once_skips().erase(techno);
    techno_effects().erase(techno);
    techno_shields().erase(techno);
    techno_types().erase(techno);
    techno_trails().erase(techno);
    // The engine owns anims attached to a dying object (its pointer-expired
    // notification), so only the bookkeeping goes; the queued requests for it
    // are dropped rather than drained into a dead object.
    anim_effects().erase(techno);
    pending_anims().erase(std::remove_if(pending_anims().begin(), pending_anims().end(),
                                        [techno](PendingAnim const &item) { return item.techno == techno; }),
                          pending_anims().end());
}

int yr_ext_techno_speed(void *techno, int speed)
{
    if (!ext_enabled() || !techno || techno_effects().empty()) return speed;
    yr_ext::AttachEffectList *list = techno_effects().find(techno);
    if (!list) return speed;
    double factor = list->speed();
    if (factor == 1.0) return speed;
    int scaled = (int)(speed * factor);
    if (scaled < 0) scaled = 0;
    if (ext_log_enabled()) std::fprintf(stderr, "ext: speed x%.2f: %d -> %d\n", factor, speed, scaled);
    return scaled;
}

int yr_ext_techno_rof(void *techno, int rof)
{
    if (!ext_enabled() || !techno || rof <= 0 || techno_effects().empty()) return rof;
    yr_ext::AttachEffectList *list = techno_effects().find(techno);
    if (!list) return rof;
    double factor = list->rof();
    if (factor == 1.0) return rof;
    int scaled = (int)(rof * factor);
    if (scaled < 1) scaled = 1;
    if (ext_log_enabled()) std::fprintf(stderr, "ext: rof x%.2f: %d -> %d\n", factor, rof, scaled);
    return scaled;
}

int yr_ext_techno_weapon_range(void *techno, int range)
{
    // Negative ranges are engine sentinels (not distances) and must retain
    // their original meaning. The normal weapon range is in leptons.
    if (!ext_enabled() || !techno || range < 0 || techno_effects().empty()) return range;
    yr_ext::AttachEffectList *list = techno_effects().find(techno);
    if (!list) return range;
    double multiplier = list->weapon_range_multiplier();
    double extra = list->weapon_range_extra();
    if (multiplier == 1.0 && extra == 0.0) return range;
    double adjusted = range * multiplier + extra;
    if (adjusted < 0.0) adjusted = 0.0;
    if (adjusted > 2147483647.0) adjusted = 2147483647.0;
    return (int)adjusted;
}

int yr_ext_techno_weapons_disabled(void *techno)
{
    if (!ext_enabled() || !techno || techno_effects().empty()) return 0;
    yr_ext::AttachEffectList *list = techno_effects().find(techno);
    return (list && list->weapons_disabled()) ? 1 : 0;
}

int yr_ext_techno_canfire_bridge_checks(int bridge_mismatch, int target_in_air)
{
    return yr_ext::can_fire_check_bridge_coordinates(bridge_mismatch != 0, target_in_air != 0) ? 1 : 0;
}

int yr_ext_infantry_mark_fire_once(void *infantry, void const *weapon_type)
{
    if (!ext_enabled() || !infantry || !weapon_type ||
        yr_ext_weapon_fire_once_reset_sequence(weapon_type)) return 0;
    infantry_fire_once_skips().insert(infantry);
    return 1;
}

int yr_ext_infantry_consume_fire_once_skip(void *infantry)
{
    if (!infantry) return 0;
    return infantry_fire_once_skips().erase(infantry) ? 1 : 0;
}

int yr_ext_shield_pips(void *techno, int is_building, int length, double rule_yellow, double rule_red,
                       int *filled, int *frame, int *empty_frame, int *delta)
{
    if (!ext_enabled() || !techno || length <= 0 || techno_shields().empty()) return 0;
    yr_ext::Shield *shield = techno_shields().find(techno);
    if (!shield || !shield->type) return 0;
    yr_ext::ShieldType const &type = *shield->type;
    if (shield->current <= 0 && type.pips_hide_if_no_strength) return 0;
    int strength = type.strength > 0 ? type.strength : 1;
    double ratio = (double)shield->current / strength;
    double yellow = type.condition_yellow >= 0.0 ? type.condition_yellow : rule_yellow;
    double red = type.condition_red >= 0.0 ? type.condition_red : rule_red;

    // Phobos's frame choice: above yellow x, above red y (else x), otherwise z
    // (else x); the engine's own frames when the type names none.
    int const *frames = is_building ? type.pip_frame_building : type.pip_frame;
    int chosen = -1;
    if (ratio > yellow && frames[0] >= 0) chosen = frames[0];
    else if (ratio > red && (frames[1] >= 0 || frames[0] >= 0)) chosen = frames[1] >= 0 ? frames[1] : frames[0];
    else if (frames[2] >= 0 || frames[0] >= 0) chosen = frames[2] >= 0 ? frames[2] : frames[0];
    if (chosen < 0) chosen = is_building ? 5 : 16;

    int count = (int)(ratio * length + 0.5);
    if (count < 0) count = 0;
    if (count > length) count = length;
    if (shield->current > 0 && count < 1) count = 1;   // Phobos clamps an active bar to 1..length
    if (filled) *filled = count;
    if (frame) *frame = chosen;
    if (empty_frame) *empty_frame = type.pip_frame_building_empty >= 0 ? type.pip_frame_building_empty : 0;
    if (delta) *delta = type.bracket_delta;
    return 1;
}

int yr_ext_armor_count(void)
{
    return (int)yr_ext::registries().armor_types.size();
}

char const *yr_ext_armor_name(int index)
{
    yr_ext::Enumerable<yr_ext::ArmorType> const &armor = yr_ext::registries().armor_types;
    return index >= 0 && index < (int)armor.size() ? armor.at(index).name.c_str() : "";
}

void yr_ext_versus_flags(double value, int *force_fire, int *retaliate, int *passive_acquire)
{
    yr_ext::VersusFlags flags = yr_ext::versus_flags(value);
    if (force_fire) *force_fire = flags.force_fire ? 1 : 0;
    if (retaliate) *retaliate = flags.retaliate ? 1 : 0;
    if (passive_acquire) *passive_acquire = flags.passive_acquire ? 1 : 0;
}

// ---- weapon extensions (yr/glue/yr_weapon.hpp) ------------------------------------

int yr_ext_weapon_laser_thickness(void const *type_key, int fallback)
{
    if (!type_key || weapon_ext().empty()) return fallback;
    auto found = weapon_ext().find(type_key);
    return found != weapon_ext().end() && found->second.laser_thickness > 0
        ? found->second.laser_thickness
        : fallback;
}

int yr_ext_weapon_laser_duration(void const *type_key, int fallback)
{
    if (!type_key || weapon_ext().empty()) return fallback;
    auto found = weapon_ext().find(type_key);
    return found != weapon_ext().end() && found->second.laser_duration > 0
        ? found->second.laser_duration
        : fallback;
}

int yr_ext_weapon_laser_outer_color(void const *type_key, int *r, int *g, int *b)
{
    if (!type_key || weapon_ext().empty()) return 0;
    auto found = weapon_ext().find(type_key);
    if (found == weapon_ext().end() || !found->second.has_laser_outer_color) return 0;
    if (r) *r = found->second.laser_outer_r;
    if (g) *g = found->second.laser_outer_g;
    if (b) *b = found->second.laser_outer_b;
    return 1;
}

int yr_ext_weapon_single_color(void const *type_key)
{
    auto found = weapon_ext().find(type_key);
    return found != weapon_ext().end() && found->second.single_color ? 1 : 0;
}

int yr_ext_weapon_burst_delay(void const *type_key, int burst_index)
{
    auto found = weapon_ext().find(type_key);
    return found == weapon_ext().end() ? -1 : yr_ext::burst_delay(found->second.burst_delays, burst_index);
}

int yr_ext_weapon_fire_once_reset_sequence(void const *type_key)
{
    if (!ext_enabled()) return 1;
    auto found = weapon_ext().find(type_key);
    return found == weapon_ext().end() || found->second.fire_once_reset_sequence ? 1 : 0;
}

void yr_ext_weapon_rof_random_delay(void const *type_key, int *minimum, int *maximum)
{
    if (!ext_enabled()) {
        if (minimum) *minimum = 0;
        if (maximum) *maximum = 2;
        return;
    }
    yr_ext::RofRandomDelay const *range = &rules_rof_random_delay();
    auto found = weapon_ext().find(type_key);
    if (found != weapon_ext().end() && found->second.rof_random_delay.present)
        range = &found->second.rof_random_delay;
    if (minimum) *minimum = range->min;
    if (maximum) *maximum = range->max;
}

double yr_ext_weapon_disk_laser_radius(void const *type_key, double fallback)
{
    if (!ext_enabled()) return fallback;
    auto found = weapon_ext().find(type_key);
    return found != weapon_ext().end() && found->second.disk_laser_radius >= 0.0
        ? found->second.disk_laser_radius
        : fallback;
}

int yr_ext_weapon_charge_turret(void const *type_key, int burst_index, int fallback)
{
    if (!ext_enabled()) return fallback;
    auto found = weapon_ext().find(type_key);
    if (found == weapon_ext().end()) return fallback;
    int delay = yr_ext::charge_turret_delay(found->second.charge_turret_delays, burst_index);
    return delay > 0 ? delay : fallback;
}

int yr_ext_weapon_omni_turn(void const *type_key)
{
    auto found = weapon_ext().find(type_key);
    return found != weapon_ext().end() && found->second.omni_turn ? 1 : 0;
}

int yr_ext_weapon_can_target(void const *weapon_key, int target_kind, int is_owner,
                             int is_ally, int is_neutral, double health_frac,
                             int vet_level, int iron_curtained)
{
    if (!ext_enabled() || !weapon_key) return 1;
    auto found = weapon_ext().find(weapon_key);
    if (found == weapon_ext().end()) return 1;
    yr_ext::TargetInfo info;
    switch (target_kind) {
    case 0: info.targets = yr_ext::target_flags::infantry; break;
    case 1: info.targets = yr_ext::target_flags::unit; break;
    case 2: info.targets = yr_ext::target_flags::building; break;
    case 3: info.targets = yr_ext::target_flags::aircraft; break;
    default: return 1;
    }
    if (is_neutral) info.houses = yr_ext::house_flags::neutral;
    else if (is_owner) info.houses = yr_ext::house_flags::owner;
    else if (is_ally) info.houses = yr_ext::house_flags::allies;
    else info.houses = yr_ext::house_flags::enemies;
    info.health_fraction = health_frac;
    info.veterancy = (vet_level >= 2) ? yr_ext::veterancy_flags::elite
                   : (vet_level == 1) ? yr_ext::veterancy_flags::veteran
                   : yr_ext::veterancy_flags::rookie;
    info.iron_curtained = (iron_curtained != 0);
    return yr_ext::can_target(found->second.can_target, info) ? 1 : 0;
}

int yr_ext_weapon_extra_warhead(void const *type_key, int weapon_damage, double dice0, double dice1,
                               int *damage, int *full)
{
    auto found = weapon_ext().find(type_key);
    if (found == weapon_ext().end()) return -1;
    yr_ext::ExtraWarhead pick = yr_ext::pick_extra_warhead(found->second, weapon_damage, {dice0, dice1});
    if (damage) *damage = pick.damage;
    if (full) *full = pick.full ? 1 : 0;
    return pick.index;
}

char const *yr_ext_weapon_extra_warhead_name(void const *type_key, int index)
{
    auto found = weapon_ext().find(type_key);
    if (found == weapon_ext().end() || index < 0 || index >= (int)found->second.extra_warheads.size()) return "";
    return found->second.extra_warheads[(size_t)index].c_str();
}

void yr_ext_ebolt_create(void *bolt, void const *weapon_key)
{
    if (!bolt) return;
    auto found = weapon_ebolt_ext().find(weapon_key);
    if (found == weapon_ebolt_ext().end()) ebolt_ext().erase(bolt);
    else ebolt_ext()[bolt] = found->second;
}

int yr_ext_ebolt_lifetime(void *bolt, int fallback)
{
    if (!ext_enabled()) return fallback;
    auto found = ebolt_ext().find(bolt);
    return found == ebolt_ext().end() ? fallback : yr_ext::ebolt_lifetime(found->second.duration);
}

void yr_ext_ebolt_destroy(void *bolt)
{
    if (bolt) ebolt_ext().erase(bolt);
}

int yr_ext_ebolt_active(void *bolt)
{
    return ebolt_ext().find(bolt) != ebolt_ext().end() ? 1 : 0;
}

int yr_ext_ebolt_arcs(void *bolt, int fallback)
{
    auto found = ebolt_ext().find(bolt);
    return found == ebolt_ext().end() ? fallback : found->second.arcs;
}

int yr_ext_ebolt_drawn(void *bolt, int strand)
{
    auto found = ebolt_ext().find(bolt);
    return found != ebolt_ext().end() && yr_ext::ebolt_drawn(found->second, strand) ? 1 : 0;
}

int yr_ext_ebolt_color(void *bolt, int strand, int *red, int *green, int *blue)
{
    auto found = ebolt_ext().find(bolt);
    return found != ebolt_ext().end() && yr_ext::ebolt_color(found->second, strand, red, green, blue) ? 1 : 0;
}

// ---- laser trails (Phobos LaserTrail, first cut) -----------------------------------
// The trails are not in the save stream: they are rebuilt as the loaded techno
// moves again (docs/BATCH2-PLAN.md). The engine seam feeds the position every
// update and draws the segments; the host never touches engine classes.

void yr_ext_techno_trails_init(void *techno, char const *type_list)
{
    if (!ext_enabled() || !techno) return;
    std::vector<int> types = yr_ext::resolve_trail_types(
        yr_ext::split_trail_types(type_list ? type_list : ""), yr_ext::registries().laser_trails);
    if (types.empty()) {
        techno_trails().erase(techno);
        return;
    }
    std::vector<yr_ext::LaserTrail> &trails = techno_trails()[techno];
    trails.clear();
    for (int type : types) {
        yr_ext::LaserTrail trail;
        trail.type = type;
        trails.push_back(trail);
    }
}

void yr_ext_techno_trails_update(void *techno, int x, int y, int z)
{
    if (!ext_enabled() || !techno || techno_trails().empty()) return;
    auto found = techno_trails().find(techno);
    if (found == techno_trails().end()) return;
    yr_ext::Enumerable<yr_ext::LaserTrailType> &types = yr_ext::registries().laser_trails;
    for (yr_ext::LaserTrail &trail : found->second) {
        if (trail.type < 0 || (size_t)trail.type >= types.size()) continue;
        yr_ext::LaserTrailType const &type = types.at((size_t)trail.type);
        yr_ext::trail_update(trail, x, y, type.ignore_vertical ? 0 : z, type.fade_duration);
    }
}

void yr_ext_techno_trails_destroy(void *techno)
{
    if (techno) techno_trails().erase(techno);
}

int yr_ext_techno_trails_count(void *techno)
{
    if (!techno || techno_trails().empty()) return 0;
    auto found = techno_trails().find(techno);
    return found == techno_trails().end() ? 0 : (int)found->second.size();
}

int yr_ext_techno_trail_info(void *techno, int index, int *house_color, int *red, int *green, int *blue)
{
    auto found = techno_trails().find(techno);
    if (found == techno_trails().end() || index < 0 || index >= (int)found->second.size()) return 0;
    int type = found->second[(size_t)index].type;
    yr_ext::Enumerable<yr_ext::LaserTrailType> &types = yr_ext::registries().laser_trails;
    if (type < 0 || (size_t)type >= types.size()) return 0;
    yr_ext::LaserTrailType const &data = types.at((size_t)type);
    if (house_color) *house_color = data.house_color ? 1 : 0;
    if (red) *red = data.red;
    if (green) *green = data.green;
    if (blue) *blue = data.blue;
    return 1;
}

int yr_ext_techno_trail_style(void *techno, int index, int *thickness, int *fade_duration)
{
    auto found = techno_trails().find(techno);
    if (found == techno_trails().end() || index < 0 || index >= (int)found->second.size()) return 0;
    int type = found->second[(size_t)index].type;
    yr_ext::Enumerable<yr_ext::LaserTrailType> &types = yr_ext::registries().laser_trails;
    if (type < 0 || (size_t)type >= types.size()) return 0;
    yr_ext::LaserTrailType const &data = types.at((size_t)type);
    if (thickness) *thickness = data.thickness > 0 ? data.thickness : 1;
    if (fade_duration) *fade_duration = data.fade_duration >= 0 ? data.fade_duration : 12;
    return 1;
}

int yr_ext_techno_trail_points(void *techno, int index)
{
    auto found = techno_trails().find(techno);
    if (found == techno_trails().end() || index < 0 || index >= (int)found->second.size()) return 0;
    return (int)found->second[(size_t)index].points.size();
}

int yr_ext_techno_trail_point(void *techno, int index, int point, int *x, int *y, int *z)
{
    auto found = techno_trails().find(techno);
    if (found == techno_trails().end() || index < 0 || index >= (int)found->second.size()) return 0;
    std::vector<yr_ext::TrailPoint> const &points = found->second[(size_t)index].points;
    if (point < 0 || point >= (int)points.size()) return 0;
    if (x) *x = points[(size_t)point].x;
    if (y) *y = points[(size_t)point].y;
    if (z) *z = points[(size_t)point].z;
    return 1;
}

int yr_ext_techno_trail_point_age(void *techno, int index, int point)
{
    auto found = techno_trails().find(techno);
    if (found == techno_trails().end() || index < 0 || index >= (int)found->second.size()) return 0;
    std::vector<yr_ext::TrailPoint> const &points = found->second[(size_t)index].points;
    if (point < 0 || point >= (int)points.size()) return 0;
    return points[(size_t)point].age;
}

int yr_ext_pending_anim_count(void)
{
    return (int)pending_anims().size();
}

void *yr_ext_pending_anim_take(int *remove, char *type_name, int size, void **anim)
{
    if (pending_anims().empty()) return nullptr;
    PendingAnim item = pending_anims().front();
    pending_anims().erase(pending_anims().begin());
    if (remove) *remove = item.remove;
    if (anim) *anim = item.anim;
    if (type_name && size > 0) {
        size_t at = 0;
        for (; at + 1 < (size_t)size && at < item.type.size(); ++at) type_name[at] = item.type[at];
        type_name[at] = '\0';
    }
    return item.techno;
}

void yr_ext_pending_anim_created(void *techno, char const *type_name, void *anim)
{
    if (!techno || !type_name || !anim) return;
    auto found = anim_effects().find(techno);
    if (found == anim_effects().end()) return;
    auto entry = found->second.find(type_name);
    if (entry != found->second.end() && entry->second == nullptr) entry->second = anim;
}

// ---- extension state in the save stream (docs/PHOBOS-PERSISTENCE.md) ---------------

namespace {
yr_ext::SideTables live_tables()
{
    return yr_ext::SideTables{techno_effects(), techno_shields(), techno_types()};
}

void report_save_error(char const *what, yr_ext::SaveError error)
{
    std::fprintf(stderr, "ext: %s: %s\n", what, yr_ext::save_error_text(error));
}
}  // namespace

int yr_ext_save_write(yr_ext_object_id_fn id_of, yr_ext_object_type_fn type_of,
                      yr_ext_site_id_fn site_id_of, yr_ext_cell_xy_fn cell_xy_of,
                      yr_ext_house_id_fn house_id_of,
                      yr_ext_write_fn write, void *context)
{
    if (!ext_enabled() || !id_of || !write) return 0;
    yr_ext::SaveContext save;
    save.id_of = [&](void *object) -> std::uint64_t { return (std::uint64_t)id_of(object, context); };
    save.type_name_of = [&](void *object) -> std::string {
        char const *name = type_of ? type_of(object, context) : nullptr;
        return std::string(name ? name : "");
    };
    yr_ext::SavedState state;
    std::vector<std::uint8_t> bytes;
    yr_ext::SaveError error = yr_ext::snapshot(live_tables(), save, state);
    if (error == yr_ext::SaveError::none && house_id_of) {
        std::map<std::uint64_t, yr_ext::SavedState::HouseStolenTech> saved_houses;
        for (auto const &entry : house_stolen_techs()) {
            if (!entry.second) continue;
            unsigned long long id = house_id_of(entry.first, context);
            if (!id) continue;
            auto &saved = saved_houses[(std::uint64_t)id];
            saved.id = (std::uint64_t)id;
            saved.mask = entry.second;
        }
        for (auto const &entry : house_factory_plans()) {
            if (!entry.second) continue;
            unsigned long long id = house_id_of(entry.first, context);
            if (!id) continue;
            auto &saved = saved_houses[(std::uint64_t)id];
            saved.id = (std::uint64_t)id;
            saved.factory_plans = entry.second;
        }
        for (auto const &entry : saved_houses) state.houses.push_back(entry.second);
    }
    if (error == yr_ext::SaveError::none && id_of) {
        for (auto const &entry : building_factory_origins()) {
            unsigned long long id = id_of(entry.first, context);
            if (!id) continue;
            state.factories.push_back(yr_ext::SavedState::FactoryOwner{(std::uint64_t)id, (std::uint8_t)entry.second});
        }
        std::sort(state.factories.begin(), state.factories.end(),
                  [](yr_ext::SavedState::FactoryOwner const &a, yr_ext::SavedState::FactoryOwner const &b) {
                      return a.id < b.id;
                  });
    }
    if (error == yr_ext::SaveError::none) error = yr_ext::encode(state, bytes);
    if (error != yr_ext::SaveError::none) {
        // The save itself must not fail: a zero length is "no extension block".
        report_save_error("state not saved", error);
        std::uint32_t zero = 0;
        write(context, &zero, (int)sizeof zero);
        return 0;
    }

    // The RadSite section: each typed site's type and its per-cell levels, keyed
    // by the site's stable id and the cell's coordinates (never a pointer).
    yr_ext::SavedRadSites rad;
    if (site_id_of && cell_xy_of) {
        for (auto const &entry : rad_sites()) {
            if (entry.second.type < 0) continue;
            if ((size_t)entry.second.type >= yr_ext::registries().rad_types.size()) continue;
            unsigned long long raw = site_id_of(entry.first, context);
            if (raw == 0 || raw > 0xFFFFFFFFull) continue;
            yr_ext::SavedRadSite saved;
            saved.id = (std::uint32_t)raw;
            saved.type = yr_ext::registries().rad_types.at((size_t)entry.second.type).name;
            for (auto const &cell : rad_cells()) {
                for (yr_ext::RadSiteLevel const &level : cell.second) {
                    if (level.site != (std::uintptr_t)entry.first) continue;
                    int x = 0, y = 0;
                    if (!cell_xy_of(cell.first, &x, &y, context)) continue;
                    saved.cells.push_back(yr_ext::SavedRadCell{x, y, level.level});
                }
            }
            rad.sites.push_back(std::move(saved));
        }
    }
    std::vector<std::uint8_t> rad_bytes;
    if (!rad.sites.empty() && yr_ext::encode_radsites(rad, rad_bytes) != yr_ext::SaveError::none) rad_bytes.clear();

    // The outer block: the techno section's length and bytes, then the RadSite
    // section's. An older block (just the techno section, starting with its
    // magic) is still read.
    std::vector<std::uint8_t> payload;
    auto put_u32 = [&payload](std::uint32_t value) {
        payload.push_back((std::uint8_t)(value & 0xFF));
        payload.push_back((std::uint8_t)((value >> 8) & 0xFF));
        payload.push_back((std::uint8_t)((value >> 16) & 0xFF));
        payload.push_back((std::uint8_t)((value >> 24) & 0xFF));
    };
    put_u32((std::uint32_t)bytes.size());
    payload.insert(payload.end(), bytes.begin(), bytes.end());
    put_u32((std::uint32_t)rad_bytes.size());
    payload.insert(payload.end(), rad_bytes.begin(), rad_bytes.end());

    std::uint32_t length = (std::uint32_t)payload.size();
    std::vector<std::uint8_t> block(4 + payload.size());
    block[0] = (std::uint8_t)(length & 0xFF);
    block[1] = (std::uint8_t)((length >> 8) & 0xFF);
    block[2] = (std::uint8_t)((length >> 16) & 0xFF);
    block[3] = (std::uint8_t)((length >> 24) & 0xFF);
    for (size_t i = 0; i < payload.size(); ++i) block[4 + i] = payload[i];
    if (!write(context, block.data(), (int)block.size())) return 0;
    return (int)block.size();
}

namespace {

// Restores the RadSite section: each saved site's type and its per-cell levels,
// by stable id and cell coordinates. A site or cell that no longer exists is
// skipped (its entries cannot belong to anything).
void apply_radsites(yr_ext::SavedRadSites const &state, yr_ext_site_find_fn site_of,
                    yr_ext_cell_at_fn cell_at, void *context)
{
    yr_ext::Enumerable<yr_ext::RadType> &types = yr_ext::registries().rad_types;
    for (yr_ext::SavedRadSite const &saved : state.sites) {
        void *site = site_of ? site_of(saved.id, context) : nullptr;
        if (!site) continue;
        int index = -1;
        for (size_t i = 0; i < types.size(); ++i)
            if (types.at(i).name == saved.type) {
                index = (int)i;
                break;
            }
        if (index < 0) continue;
        yr_ext::RadType const &type = types.at((size_t)index);
        rad_sites()[site].type = index;
        for (yr_ext::SavedRadCell const &cell : saved.cells) {
            void *target = cell_at ? cell_at(cell.x, cell.y, context) : nullptr;
            if (!target) continue;
            std::vector<yr_ext::RadSiteLevel> &entries = rad_cells()[target];
            yr_ext::rad_update_levels(entries, (std::uintptr_t)site, index,
                                      yr_ext::RadPhase::Radiate, cell.level, type.level_max);
            if (entries.empty()) rad_cells().erase(target);
        }
    }
}

}  // namespace

int yr_ext_save_read(yr_ext_find_fn find, yr_ext_object_type_fn type_of,
                     yr_ext_site_find_fn site_of, yr_ext_cell_at_fn cell_at,
                     yr_ext_house_find_fn house_of,
                     yr_ext_save_read_fn read, void *context)
{
    if (!ext_enabled() || !read) return 0;
    std::uint32_t length = 0;
    if (!read(context, &length, (int)sizeof length) || length == 0) return 0;
    yr_ext::SaveLimits limits;
    if (length > limits.max_stream) {
        report_save_error("saved state refused", yr_ext::SaveError::stream_limit);
        return 0;
    }
    std::vector<std::uint8_t> bytes(length);
    if (!read(context, bytes.data(), (int)length)) {
        report_save_error("saved state refused", yr_ext::SaveError::truncated);
        return 0;
    }

    // The outer block: the techno section, then the RadSite section. An older
    // block is the techno section alone and starts with its own magic.
    std::vector<std::uint8_t> techno_bytes;
    std::vector<std::uint8_t> rad_bytes;
    std::uint32_t first = 0;
    if (bytes.size() >= 4) first = (std::uint32_t)bytes[0] | ((std::uint32_t)bytes[1] << 8) |
                                  ((std::uint32_t)bytes[2] << 16) | ((std::uint32_t)bytes[3] << 24);
    if (first == yr_ext::kSaveMagic) {
        techno_bytes = bytes;
    } else {
        size_t at = 0;
        auto take_u32 = [&bytes, &at](std::uint32_t &value) {
            if (at + 4 > bytes.size()) return false;
            value = (std::uint32_t)bytes[at] | ((std::uint32_t)bytes[at + 1] << 8) |
                    ((std::uint32_t)bytes[at + 2] << 16) | ((std::uint32_t)bytes[at + 3] << 24);
            at += 4;
            return true;
        };
        std::uint32_t techno_len = 0;
        if (!take_u32(techno_len) || techno_len > bytes.size() - at) {
            report_save_error("saved state refused", yr_ext::SaveError::truncated);
            return 0;
        }
        techno_bytes.assign(bytes.begin() + at, bytes.begin() + at + techno_len);
        at += techno_len;
        std::uint32_t rad_len = 0;
        if (take_u32(rad_len) && rad_len <= bytes.size() - at)
            rad_bytes.assign(bytes.begin() + at, bytes.begin() + at + rad_len);
    }

    yr_ext::LoadContext load_context;
    load_context.object_of = [&](std::uint64_t id) -> void * {
        return find ? find((unsigned long long)id, context) : nullptr;
    };
    load_context.type_name_of = [&](void *object) -> std::string {
        char const *name = type_of ? type_of(object, context) : nullptr;
        return std::string(name ? name : "");
    };
    yr_ext::LoadResult result = yr_ext::load(techno_bytes, live_tables(), load_context);
    if (result.error != yr_ext::SaveError::none) {
        report_save_error("saved state not applied", result.error);
        return 0;
    }
    std::fprintf(stderr, "ext: saved state applied: %u object(s), %u effect(s)\n",
                 result.objects, result.effects);
    {
        yr_ext::SavedState state;
        yr_ext::SaveError error = yr_ext::decode(techno_bytes, state, limits);
        if (error != yr_ext::SaveError::none) report_save_error("house/factory extension state not applied", error);
        else {
            if (house_of) for (yr_ext::SavedState::HouseStolenTech const &saved : state.houses) {
            void *house = house_of((unsigned long long)saved.id, context);
            if (house) {
                if (saved.mask) house_stolen_techs()[house] = saved.mask;
                if (saved.factory_plans) house_factory_plans()[house] = saved.factory_plans;
            }
        }
            for (yr_ext::SavedState::FactoryOwner const &saved : state.factories) {
                void *factory = find ? find((unsigned long long)saved.id, context) : nullptr;
                if (factory) building_factory_origins()[factory] = saved.initial_owner;
            }
        }
    }
    if (!rad_bytes.empty()) {
        yr_ext::SavedRadSites state;
        yr_ext::SaveError error = yr_ext::decode_radsites(rad_bytes, state);
        if (error != yr_ext::SaveError::none) report_save_error("radiation state not applied", error);
        else apply_radsites(state, site_of, cell_at, context);
    }
    return (int)length;
}

void yr_ext_save_begin(void)
{
    techno_effects().clear();
    techno_shields().clear();
    techno_types().clear();
    house_stolen_techs().clear();
    building_factory_origins().clear();
    house_factory_plans().clear();
    bullet_trajectories().clear();
    // Radiation state is not in the save stream: the loaded sites start
    // untyped, so stale entries keyed by reused addresses must go.
    rad_cells().clear();
    rad_sites().clear();
    rad_cell_sites().clear();
    techno_trails().clear();
    anim_effects().clear();
    pending_anims().clear();
}

// ---- projectile trajectories (Phobos Straight, first cut) -------------------------
// Every function is a no-op when the layer is off or the bullet's type has no
// trajectory, so the vanilla bullet path is unchanged then. The state is keyed
// by the BulletClass pointer only: no member is added to the engine's classes.

void yr_ext_cache_bullet_type(void const *type_key, char const *type_name)
{
    if (!type_key || !type_name || !rules_source()) return;
    yr_ext::TrajectoryType type = yr_ext::read_trajectory_type(*rules_source(), type_name);
    if (type.enabled) bullet_trajectory_types()[type_key] = type;
    yr_ext::load_bullet_ext(*rules_source(), type_name, bullet_ext()[type_key]);
}

void yr_ext_bullet_unlimbo_ex(void *bullet, void const *type_key,
                              int source_x, int source_y, int source_z,
                              int target_x, int target_y, int target_z,
                              int can_lead, double gravity,
                              double *velocity_x, double *velocity_y, double *velocity_z)
{
    if (!bullet) return;
    bullet_trajectories().erase(bullet);
    auto found = bullet_trajectory_types().find(type_key);
    if (found == bullet_trajectory_types().end() || !found->second.enabled) return;

    yr_ext::TrajectoryState state;
    state.type = found->second;
    yr_ext::Vec3 velocity{velocity_x ? *velocity_x : 0.0, velocity_y ? *velocity_y : 0.0,
                          velocity_z ? *velocity_z : 0.0};
    yr_ext::trajectory_launch(state, yr_ext::Vec3{(double)source_x, (double)source_y, (double)source_z},
                              yr_ext::Vec3{(double)target_x, (double)target_y, (double)target_z},
                              can_lead != 0, velocity, gravity);
    if (velocity_x) *velocity_x = velocity.x;
    if (velocity_y) *velocity_y = velocity.y;
    if (velocity_z) *velocity_z = velocity.z;
    bullet_trajectories().find_or_make(bullet) = state;
}

void yr_ext_bullet_unlimbo(void *bullet, void const *type_key,
                           int source_x, int source_y, int source_z,
                           int target_x, int target_y, int target_z,
                           int can_lead,
                           double *velocity_x, double *velocity_y, double *velocity_z)
{
    yr_ext_bullet_unlimbo_ex(bullet, type_key, source_x, source_y, source_z,
                             target_x, target_y, target_z, can_lead, 6.0,
                             velocity_x, velocity_y, velocity_z);
}

int yr_ext_bullet_ai(void *bullet,
                     int position_x, int position_y, int position_z,
                     int target_x, int target_y, int target_z,
                     double gravity,
                     int *target_out_x, int *target_out_y, int *target_out_z,
                     double *velocity_x, double *velocity_y, double *velocity_z)
{
    if (!bullet) return 0;
    yr_ext::TrajectoryState *state = bullet_trajectories().find(bullet);
    if (!state) return 0;

    yr_ext::Vec3 position{(double)position_x, (double)position_y, (double)position_z};
    yr_ext::Vec3 current_target{(double)target_x, (double)target_y, (double)target_z};
    yr_ext::Vec3 velocity{velocity_x ? *velocity_x : 0.0, velocity_y ? *velocity_y : 0.0,
                          velocity_z ? *velocity_z : 0.0};
    yr_ext::TrajectoryStep step = yr_ext::trajectory_update(*state, position, current_target, velocity, gravity);

    if (step.reaimed) {
        if (target_out_x) *target_out_x = (int)step.aim.x;
        if (target_out_y) *target_out_y = (int)step.aim.y;
        if (target_out_z) *target_out_z = (int)step.aim.z;
    }
    if (velocity_x) *velocity_x = step.velocity.x;
    if (velocity_y) *velocity_y = step.velocity.y;
    if (velocity_z) *velocity_z = step.velocity.z;

    if (step.detonate) bullet_trajectories().erase(bullet);
    return step.detonate ? 1 : 0;
}

void yr_ext_bullet_load_begin(void *bullet)
{
    if (bullet) bullet_trajectories().erase(bullet);
}

void yr_ext_bullet_load_end(void *bullet, void const *type_key,
                            int position_x, int position_y, int position_z,
                            int target_x, int target_y, int target_z)
{
    if (!bullet) return;
    auto found = bullet_trajectory_types().find(type_key);
    if (found == bullet_trajectory_types().end() || !found->second.enabled) return;
    bullet_trajectories().find_or_make(bullet) =
        yr_ext::trajectory_restore(found->second, yr_ext::Vec3{(double)position_x, (double)position_y, (double)position_z},
                                  yr_ext::Vec3{(double)target_x, (double)target_y, (double)target_z});
}

void yr_ext_bullet_destroy(void *bullet)
{
    if (bullet) bullet_trajectories().erase(bullet);
}

// ---- multi-type radiation fields (Phobos RadSite, first cut) -----------------------
// Every function is a no-op when the layer is off or the site has no RadType, so
// the engine's own radiation path is unchanged then. The state is keyed by the
// RadSiteClass and CellClass pointers only: no member is added to the engine's
// classes (and none of it is in the save stream; see docs/RADSITE-INTEGRATION.md).

void yr_ext_rad_defaults(int level_max, int level_delay, int light_delay, int application_delay,
                         int duration_multiple, double level_factor, double light_factor,
                         double tint_factor, int red, int green, int blue,
                         int use_global_application_delay, char const *warhead_name)
{
    if (!ext_enabled()) return;
    yr_ext::RadDefaults &defaults = yr_ext::registries().rad_defaults;
    defaults.level_max = level_max;
    defaults.level_delay = level_delay;
    defaults.light_delay = light_delay;
    defaults.application_delay = application_delay;
    defaults.duration_multiple = duration_multiple;
    defaults.level_factor = level_factor;
    defaults.light_factor = light_factor;
    defaults.tint_factor = tint_factor;
    defaults.red = red;
    defaults.green = green;
    defaults.blue = blue;
    defaults.use_global_application_delay = use_global_application_delay != 0;
    defaults.warhead = warhead_name ? warhead_name : "";
}

void yr_ext_cache_weapon_type(void const *type_key, char const *type_name)
{
    if (!type_key || !type_name || !rules_source()) return;
    // The weapon's own extensions (yr/glue/yr_weapon.hpp): read here, in the
    // post-load pass, so no WeaponTypeClass::Read_INI row is edited (Ares owns
    // those).
    yr_ext::load_weapon_ext(*rules_source(), type_name, weapon_ext()[type_key]);
    yr_ext::load_ebolt_ext(*rules_source(), type_name, weapon_ebolt_ext()[type_key]);
    std::string name = rules_source()->read(type_name, "RadType");
    if (name.empty() || name == "<none>" || name == "none") return;
    yr_ext::Enumerable<yr_ext::RadType> &types = yr_ext::registries().rad_types;
    yr_ext::RadType *type = types.find(name);
    if (!type) {
        std::fprintf(stderr, "ext: weapon %s names unknown radiation type %s\n", type_name, name.c_str());
        return;
    }
    for (size_t i = 0; i < types.size(); ++i)
        if (&types.at(i) == type) {
            weapon_rad_types()[type_key] = (int)i;
            break;
        }
}

int yr_ext_weapon_has_rad_type(void const *weapon_type)
{
    return weapon_type && weapon_rad_types().find(weapon_type) != weapon_rad_types().end() ? 1 : 0;
}

void yr_ext_cache_anim_type(void const *type_key, char const *x_offset, char const *crater_destroy_tiberium,
                            char const *detached_report, char const *tiled_interval,
                            char const *tiled_align_to_center, char const *theater_palette)
{
    if (!ext_enabled() || !type_key) return;
    yr_ext::AnimTypeExtData data = yr_ext::anim_ext_from_strings(
        x_offset ? x_offset : "", crater_destroy_tiberium ? crater_destroy_tiberium : "",
        detached_report ? detached_report : "", tiled_interval ? tiled_interval : "",
        tiled_align_to_center ? tiled_align_to_center : "", theater_palette ? theater_palette : "");
    if (data.has_x_offset || data.crater_destroy_tiberium_present || data.detached_report_present ||
        data.tiled_interval_present || data.tiled_align_present || data.theater_palette_present)
        anim_type_ext()[type_key] = data;
    else anim_type_ext().erase(type_key);
}

int yr_ext_anim_x_offset(void const *type_key, int fallback)
{
    if (!ext_enabled()) return fallback;
    auto found = anim_type_ext().find(type_key);
    return found != anim_type_ext().end() ? found->second.x_offset : fallback;
}

int yr_ext_anim_crater_destroy_tiberium(void const *type_key, int fallback)
{
    if (!ext_enabled()) return fallback;
    auto found = anim_type_ext().find(type_key);
    if (found != anim_type_ext().end() && found->second.crater_destroy_tiberium_present)
        return found->second.crater_destroy_tiberium ? 1 : 0;
    // Phobos RulesExt::AnimCraterDestroyTiberium (default true): the [General] value.
    if (rules_source()) {
        std::string value = rules_source()->read("General", "AnimCraterDestroyTiberium");
        if (!value.empty()) return yr_ext::parse_bool(value, fallback != 0) ? 1 : 0;
    }
    return fallback;
}

int yr_ext_anim_detached_report(void const *type_key)
{
    if (!ext_enabled()) return -1;
    auto found = anim_type_ext().find(type_key);
    if (found == anim_type_ext().end() || !found->second.detached_report_present) return -1;
    return found->second.detached_report;
}

int yr_ext_anim_tiled_interval(void const *type_key, int fallback)
{
    if (!ext_enabled()) return fallback;
    auto found = anim_type_ext().find(type_key);
    if (found == anim_type_ext().end() || !found->second.tiled_interval_present) return fallback;
    return found->second.tiled_interval > 0 ? found->second.tiled_interval : fallback;
}

int yr_ext_anim_tiled_align_to_center(void const *type_key, int fallback)
{
    if (!ext_enabled()) return fallback;
    auto found = anim_type_ext().find(type_key);
    if (found == anim_type_ext().end() || !found->second.tiled_align_present) return fallback;
    return found->second.tiled_align_to_center ? 0 : fallback;
}

int yr_ext_anim_theater_palette(void const *type_key, int fallback)
{
    if (!ext_enabled()) return fallback;
    auto found = anim_type_ext().find(type_key);
    if (found == anim_type_ext().end() || !found->second.theater_palette_present) return fallback;
    return found->second.theater_palette ? 1 : 0;
}

int yr_ext_anim_hide_if_no_ore(void const *type_key)
{
    if (!ext_enabled()) return 0;
    // The full section is in the generic INI table (the AnimType read seam).
    int threshold = yr_ext::parse_int(yr_ext_ini_string(type_key, "HideIfNoOre.Threshold"), 0);
    return threshold < 0 ? -threshold : threshold;
}

int yr_ext_anim_extra_shadow(void const *type_key)
{
    if (!ext_enabled()) return 1;
    return yr_ext::parse_bool(yr_ext_ini_string(type_key, "ExtraShadow"), true) ? 1 : 0;
}

int yr_ext_fix_repair_step_cost(void)
{
    if (!ext_enabled() || !rules_source()) return 0;
    return yr_ext::parse_bool(rules_source()->read("General", "FixRepairStepCost"), false) ? 1 : 0;
}

int yr_ext_general_bool(char const *key, int fallback)
{
    if (!key || !*key || !ext_enabled() || !rules_source()) return fallback != 0 ? 1 : 0;
    std::string value = rules_source()->read("General", key);
    return value.empty() ? (fallback != 0 ? 1 : 0)
                         : (yr_ext::parse_bool(value, fallback != 0) ? 1 : 0);
}

int yr_ext_repair_step_cost(int raw_cost, int max_strength, int repair_step, int repair_percent)
{
    return yr_ext::repair_step_cost(raw_cost, max_strength, repair_step, repair_percent,
                                    yr_ext_fix_repair_step_cost() != 0);
}

int yr_ext_techno_drain_money_amount(void const *type_key, int fallback)
{
    if (!ext_enabled()) return fallback;
    std::string text = yr_ext_ini_string(type_key, "DrainMoneyAmount");
    return text.empty() ? fallback : yr_ext::parse_int(text, fallback);
}

int yr_ext_techno_drain_money_frame_delay(void const *type_key, int fallback)
{
    if (!ext_enabled()) return fallback;
    std::string text = yr_ext_ini_string(type_key, "DrainMoneyFrameDelay");
    int value = text.empty() ? fallback : yr_ext::parse_int(text, fallback);
    return value > 0 ? value : fallback;   // the engine takes a modulo by it
}

int yr_ext_default_mirage_disguise_count(void const *type_key)
{
    if (!ext_enabled()) return 0;
    return (int)yr_ext::split_names(yr_ext_ini_string(type_key, "DefaultMirageDisguises")).size();
}

bool yr_ext_default_mirage_disguise(void const *type_key, int index, char *out, int size)
{
    if (!ext_enabled() || !out || size <= 0) return false;
    std::vector<std::string> names =
        yr_ext::split_names(yr_ext_ini_string(type_key, "DefaultMirageDisguises"));
    if (names.empty()) return false;
    int count = (int)names.size();
    std::string const &name = names[((index % count) + count) % count];
    strncpy(out, name.c_str(), (size_t)size - 1);
    out[size - 1] = 0;
    return true;
}

double yr_ext_techno_occupy_rof_multiplier(void const *type_key, double fallback)
{
    if (!ext_enabled()) return fallback;
    std::string text = yr_ext_ini_string(type_key, "BuildingOccupyROFMult");
    return text.empty() ? fallback : yr_ext::parse_double(text, fallback);
}

double yr_ext_techno_bunker_rof_multiplier(void const *type_key, double fallback)
{
    if (!ext_enabled()) return fallback;
    std::string text = yr_ext_ini_string(type_key, "BuildingBunkerROFMult");
    return text.empty() ? fallback : yr_ext::parse_double(text, fallback);
}

int yr_ext_building_considered_vehicle(void const *type_key)
{
    if (!ext_enabled()) return -1;
    std::string text = yr_ext_ini_string(type_key, "ConsideredVehicle");
    return text.empty() ? -1 : (yr_ext::parse_bool(text, false) ? 1 : 0);
}

int yr_ext_anim_use_object_layer(void const *type_key)
{
    if (!ext_enabled()) return -1;
    std::string text = yr_ext_ini_string(type_key, "Layer.UseObjectLayer");
    return text.empty() ? -1 : (yr_ext::parse_bool(text, false) ? 1 : 0);
}

int yr_ext_terrain_passable(void const *type_key, int spawns_tiberium)
{
    if (!ext_enabled()) return 0;
    std::string type_value = yr_ext_ini_string(type_key, "IsPassable");
    if (!type_value.empty()) return yr_ext::parse_bool(type_value, false) ? 1 : 0;
    // Phobos RulesExt::Terrain_IsPassable / Tibtree_IsPassable (both false).
    if (rules_source()) {
        std::string value = rules_source()->read(
            "General", spawns_tiberium ? "Tibtree.IsPassable" : "Terrain.IsPassable");
        if (!value.empty()) return yr_ext::parse_bool(value, false) ? 1 : 0;
    }
    return 0;
}

int yr_ext_techno_use_disguise_speed(void const *type_key)
{
    if (!ext_enabled()) return 0;
    std::string type_value = yr_ext_ini_string(type_key, "UseDisguiseMovementSpeed");
    if (!type_value.empty()) return yr_ext::parse_bool(type_value, false) ? 1 : 0;
    // Phobos RulesExt::UseDisguiseMovementSpeed (false).
    if (rules_source())
        return yr_ext::parse_bool(rules_source()->read("General", "UseDisguiseMovementSpeed"), false) ? 1 : 0;
    return 0;
}

std::map<int, int> &factory_plant_counts()
{
    static std::map<int, int> counts;
    return counts;
}

int yr_ext_factory_plant_max_count(void const *type_key, int fallback)
{
    if (!ext_enabled()) return fallback;
    std::string text = yr_ext_ini_string(type_key, "FactoryPlant.MaxCount");
    return text.empty() ? fallback : yr_ext::parse_int(text, fallback);
}

namespace {

bool name_in_type_list(std::string const &list, char const *name)
{
    if (!name || !*name) return false;
    std::string wanted(name);
    std::transform(wanted.begin(), wanted.end(), wanted.begin(),
                   [](unsigned char c) { return (char)std::tolower(c); });
    for (std::string item : yr_ext::split_names(list)) {
        std::transform(item.begin(), item.end(), item.begin(),
                       [](unsigned char c) { return (char)std::tolower(c); });
        if (item == wanted) return true;
    }
    return false;
}

}  // namespace

int yr_ext_factory_plant_is_restricted(void const *type_key)
{
    if (!ext_enabled() || !type_key) return 0;
    char const *allow = yr_ext_ini_string(type_key, "FactoryPlant.AllowTypes");
    char const *disallow = yr_ext_ini_string(type_key, "FactoryPlant.DisallowTypes");
    return (allow && *allow) || (disallow && *disallow) ? 1 : 0;
}

int yr_ext_factory_plant_applies(void const *type_key, char const *product_name)
{
    if (!yr_ext_factory_plant_is_restricted(type_key) || !product_name) return 0;
    std::string allow = yr_ext_ini_string(type_key, "FactoryPlant.AllowTypes");
    std::string disallow = yr_ext_ini_string(type_key, "FactoryPlant.DisallowTypes");
    if (!allow.empty() && !name_in_type_list(allow, product_name)) return 0;
    if (!disallow.empty() && name_in_type_list(disallow, product_name)) return 0;
    return 1;
}

double yr_ext_techno_factory_plant_multiplier(void const *type_key)
{
    if (!ext_enabled() || !type_key) return 1.0;
    return yr_ext_ini_double((void *)type_key, "FactoryPlant.Multiplier", 1.0);
}

double yr_ext_building_units_repair_rate(void const *type_key, double fallback)
{
    if (!ext_enabled()) return fallback;
    std::string text = yr_ext_ini_string(type_key, "Units_RepairRate");
    return text.empty() ? fallback : yr_ext::parse_double(text, fallback);
}

int yr_ext_attack_move_ignore_weapon_check(void)
{
    if (!ext_enabled() || !rules_source()) return 0;
    return yr_ext::parse_bool(rules_source()->read("General", "AttackMove.IgnoreWeaponCheck"), false) ? 1 : 0;
}

void yr_ext_cost_multipliers_begin(void)
{
    factory_plant_counts().clear();
}

int yr_ext_factory_plant_counts(int type_index, int max_count)
{
    int &count = factory_plant_counts()[type_index];
    if (max_count > -1 && count >= max_count) return 0;
    ++count;
    return 1;
}

int yr_ext_event_persistable(int event_kind)
{
    if (!ext_enabled()) return -1;
    return yr_ext::trigger_event_persistable(event_kind) ? 1 : -1;
}

int yr_ext_aircraft_curley_shuffle(void const *type_key, int fallback)
{
    if (!ext_enabled()) return fallback;
    auto found = aircraft_ext().find(type_key);
    return found != aircraft_ext().end() ? found->second.curley_shuffle : fallback;
}

double yr_ext_unit_harvester_dump_rate(void const *type_key, double fallback)
{
    if (!ext_enabled()) return fallback;
    auto found = unit_dump_rate().find(type_key);
    return found != unit_dump_rate().end() ? found->second : fallback;
}

double yr_ext_unit_harvester_load_rate(void const *type_key, double fallback)
{
    if (!ext_enabled()) return fallback;
    auto found = unit_load_rate().find(type_key);
    return found != unit_load_rate().end() ? found->second : fallback;
}

double yr_ext_bullet_gravity(void const *type_key, double fallback, int floater)
{
    if (!ext_enabled()) return fallback;
    auto found = bullet_ext().find(type_key);
    if (found == bullet_ext().end()) return fallback;
    return yr_ext::adjusted_gravity(found->second, fallback, floater != 0);
}

void yr_ext_bullet_cluster_scatter_bounds(void const *type_key, int *minimum, int *maximum)
{
    if (!minimum || !maximum) return;
    auto found = bullet_ext().find(type_key);
    yr_ext::BulletExtData defaults;
    yr_ext::BulletExtData const &data = ext_enabled() && found != bullet_ext().end() ? found->second : defaults;
    *minimum = data.cluster_scatter_min;
    *maximum = data.cluster_scatter_max;
}

int yr_ext_bullet_aa_only(void const *type_key)
{
    if (!ext_enabled()) return 0;
    auto found = bullet_ext().find(type_key);
    return found != bullet_ext().end() && found->second.aa_only ? 1 : 0;
}

int yr_ext_bullet_subject_flags(void const *type_key)
{
    if (!ext_enabled() || !type_key) return 0;
    auto found = bullet_ext().find(type_key);
    if (found == bullet_ext().end()) return 0;
    int flags = 0;
    if (found->second.has_subject_to_land && found->second.subject_to_land) flags |= 1;
    if (found->second.has_subject_to_water && found->second.subject_to_water) flags |= 2;
    if (found->second.parachuted) flags |= 4;
    return flags;
}

int yr_ext_bullet_safety_altitude(void const *type_key, int fallback)
{
    if (!ext_enabled()) return fallback;
    auto found = bullet_ext().find(type_key);
    if (found == bullet_ext().end() || !found->second.has_missile_safety_altitude) return fallback;
    return found->second.missile_safety_altitude;
}

int yr_ext_house_factory_claim(void *house, int category, void *factory)
{
    if (!ext_enabled() || !house || !factory) return 0;
    return yr_ext::claim(house_parallel()[house], category, factory) ? 1 : 0;
}

void yr_ext_house_factory_clear(void *house, int category, void *factory)
{
    if (!house || !factory) return;
    auto found = house_parallel().find(house);
    if (found == house_parallel().end()) return;
    yr_ext::clear(found->second, category, factory);
    if (yr_ext::empty(found->second)) house_parallel().erase(found);
}

void yr_ext_house_factory_destroyed(void *factory)
{
    if (!factory) return;
    for (auto found = house_parallel().begin(); found != house_parallel().end();) {
        yr_ext::clear_factory(found->second, factory);
        if (yr_ext::empty(found->second)) found = house_parallel().erase(found);
        else ++found;
    }
}

void yr_ext_ini_store(void *type_key, char const *key, char const *value)
{
    if (!ext_enabled() || !type_key || !key) return;
    if (*key == 'F' || *key == 'f') {
        CaseInsensitiveLess less;
        std::string name(key);
        auto same = [&](std::string const &s) { return !less(name, s) && !less(s, name); };
        unsigned bit = same("FactoryOwners") ? 1u : same("FactoryOwners.Forbidden") ? 2u : 0u;
        if (bit) {
            auto &keys = factory_owner_keys();
            if (value) keys[type_key] |= bit;
            else if (auto it = keys.find(type_key); it != keys.end()) {
                it->second &= ~bit;
                if (!it->second) keys.erase(it);
            }
        }
    }
    if (value) {
        ini_values()[type_key][key] = value;
        return;
    }
    auto found = ini_values().find(type_key);
    if (found != ini_values().end()) found->second.erase(key);
}

char const *yr_ext_ini_string(void const *type_key, char const *key)
{
    if (!type_key || !key) return "";
    auto found = ini_values().find((void *)type_key);   // the table is keyed by the engine pointer
    if (found == ini_values().end()) return "";
    auto item = found->second.find(key);
    return item == found->second.end() ? "" : item->second.c_str();
}

int yr_ext_ini_has(void const *type_key, char const *key)
{
    if (!type_key || !key) return 0;
    auto found = ini_values().find((void *)type_key);
    return found != ini_values().end() && found->second.find(key) != found->second.end() ? 1 : 0;
}

int yr_ext_prerequisite_alternatives(void const *type_key, void *context,
                                     yr_ext_prerequisite_owned_fn owned)
{
    if (!ext_enabled() || !type_key || !owned) return 0;
    bool has_list0 = yr_ext_ini_has(type_key, "Prerequisite.List0") != 0;
    bool has_count = yr_ext_ini_has(type_key, "Prerequisite.Lists") != 0;
    char const *count_text = yr_ext_ini_string(type_key, "Prerequisite.Lists");
    int count = has_count ? yr_ext::parse_int(count_text, -1) : 0;
    bool invalid_count = count < 0 || count > 32;
    if (invalid_count && !has_list0) {
        static std::set<void const *> warned;
        if (warned.insert(type_key).second)
            fprintf(stderr, "yr-ext: type@%p: unsupported Prerequisite.Lists value '%s'; using engine prerequisites\n",
                    type_key, count_text);
        return 0;
    }

    int safe_count = invalid_count ? 0 : count;
    std::vector<std::string> extra;
    extra.reserve((size_t)safe_count);
    for (int i = 1; i <= safe_count; ++i) {
        std::string key = "Prerequisite.List" + std::to_string(i);
        extra.push_back(yr_ext_ini_string(type_key, key.c_str()));
    }
    auto is_owned = [context, owned](std::string const &name) {
        return owned(context, name.c_str());
    };
    yr_ext::PrerequisiteAlternativeDecision decision = yr_ext::prerequisite_alternatives(
        safe_count, has_list0, yr_ext_ini_string(type_key, "Prerequisite.List0"), extra, is_owned);
    decision.malformed = decision.malformed || invalid_count;
    if (decision.malformed) {
        static std::set<void const *> warned;
        if (warned.insert(type_key).second)
            fprintf(stderr, "yr-ext: type@%p: unsupported alternate prerequisite input; unknown or malformed entries are masked\n",
                    type_key);
    }
    if (!decision.configured) return 0;
    if (decision.replace_default) return decision.satisfied ? 1 : -1;
    return decision.satisfied ? 1 : 0;
}

int yr_ext_negative_prerequisites(void const *type_key, void *context,
                                  yr_ext_prerequisite_owned_fn owned)
{
    if (!ext_enabled() || !type_key || !owned ||
        !yr_ext_ini_has(type_key, "Prerequisite.Negative")) return 0;
    auto is_owned = [context, owned](std::string const &name) {
        return owned(context, name.c_str());
    };
    yr_ext::NegativePrerequisiteDecision decision = yr_ext::negative_prerequisites(
        yr_ext_ini_string(type_key, "Prerequisite.Negative"), is_owned);
    if (decision.malformed) {
        static std::set<void const *> warned;
        if (warned.insert(type_key).second)
            fprintf(stderr, "yr-ext: type@%p: unsupported Prerequisite.Negative input; unknown or malformed entries are masked\n",
                    type_key);
        return -1;
    }
    return decision.blocks ? 1 : 0;
}

int yr_ext_required_theater(void const *type_key, char const *current_theater)
{
    if (!ext_enabled() || !type_key || !current_theater || !*current_theater ||
        !yr_ext_ini_has(type_key, "Prerequisite.RequiredTheaters")) return 1;
    yr_ext::RequiredTheaterDecision decision = yr_ext::required_theaters(
        yr_ext_ini_string(type_key, "Prerequisite.RequiredTheaters"), current_theater);
    if (decision.malformed) {
        static std::set<void const *> warned;
        if (warned.insert(type_key).second)
            fprintf(stderr, "yr-ext: type@%p: unsupported Prerequisite.RequiredTheaters input; unknown or malformed entries are masked\n",
                    type_key);
        return -1;
    }
    return decision.allowed ? 1 : 0;
}

int yr_ext_house_mark_stolen_tech(void *house_key, int index)
{
    if (!ext_enabled() || !house_key || index < 0 || index > 31) return 0;
    house_stolen_techs()[house_key] |= (std::uint32_t(1) << index);
    return 1;
}

int yr_ext_house_has_stolen_tech(void const *house_key, int index)
{
    if (!house_key || index < 0 || index > 31) return -1;
    auto found = house_stolen_techs().find((void *)house_key);
    return found != house_stolen_techs().end() && (found->second & (std::uint32_t(1) << index)) ? 1 : 0;
}

int yr_ext_prerequisite_stolen_techs(void const *type_key, void const *house_key)
{
    if (!ext_enabled() || !type_key || !house_key ||
        !yr_ext_ini_has(type_key, "Prerequisite.StolenTechs")) return 0;
    yr_ext::StolenTechPrerequisiteDecision decision = yr_ext::stolen_tech_prerequisites(
        yr_ext_ini_string(type_key, "Prerequisite.StolenTechs"), [house_key](int index) {
            return yr_ext_house_has_stolen_tech(house_key, index) == 1;
        });
    if (decision.malformed) {
        static std::set<void const *> warned;
        if (warned.insert(type_key).second)
            fprintf(stderr, "yr-ext: type@%p: unsupported Prerequisite.StolenTechs input; unknown or malformed entries are masked\n",
                    type_key);
        return -2;
    }
    if (!decision.configured) return 0;
    return decision.satisfied ? 1 : -1;
}

int yr_ext_factory_owners_configured(void const *type_key)
{
    return ext_enabled() && factory_owner_keys().count(type_key) != 0;
}

int yr_ext_factory_owners_allowed(void const *type_key, int const *live_origins,
                                  int origin_count, unsigned int permanent_plan_mask,
                                  int is_building, int is_ai,
                                  yr_ext_factory_owner_resolve_fn resolve, void *context)
{
    if (!ext_enabled() || !type_key) return 1;
    bool has_allowed = yr_ext_ini_has(type_key, "FactoryOwners") != 0;
    bool has_forbidden = yr_ext_ini_has(type_key, "FactoryOwners.Forbidden") != 0;
    if (!has_allowed && !has_forbidden) return 1;
    if (origin_count < 0 || origin_count > 256 || (origin_count && !live_origins) || !resolve) {
        static std::set<void const *> warned;
        if (warned.insert(type_key).second)
            fprintf(stderr, "yr-ext: type@%p: unsupported FactoryOwners adapter input; using vanilla production check\n", type_key);
        return -1;
    }
    yr_ext::FactoryOwnerPolicy policy = yr_ext::parse_factory_owner_policy(
        has_allowed ? yr_ext_ini_string(type_key, "FactoryOwners") : "",
        has_forbidden ? yr_ext_ini_string(type_key, "FactoryOwners.Forbidden") : "",
        [resolve, context](std::string const &name) { return resolve(context, name.c_str()); });
    std::vector<int> origins;
    origins.reserve((size_t)origin_count);
    for (int i = 0; i < origin_count; ++i) origins.push_back(live_origins[i]);
    yr_ext::FactoryOwnerDecision decision = yr_ext::factory_owner_decision(
        policy, origins, (std::uint32_t)permanent_plan_mask, is_building != 0, is_ai != 0);
    if (decision.malformed) {
        static std::set<void const *> warned;
        if (warned.insert(type_key).second)
            fprintf(stderr, "yr-ext: type@%p: unsupported FactoryOwners country; using vanilla production check\n", type_key);
        return -1;
    }
    return decision.allowed ? 1 : 0;
}

int yr_ext_building_factory_owner_register(void *building_key, int initial_owner)
{
    if (!ext_enabled() || !building_key || initial_owner < 0 || initial_owner >= 32) return -1;
    auto inserted = building_factory_origins().emplace(building_key, initial_owner);
    return inserted.first->second;
}

int yr_ext_building_factory_owner(void const *building_key)
{
    if (!building_key) return -1;
    auto found = building_factory_origins().find((void *)building_key);
    return found == building_factory_origins().end() ? -1 : found->second;
}

int yr_ext_building_factory_owner_capture(void *building_key, void const *building_type_key,
                                          void *new_house_key)
{
    if (!ext_enabled() || !building_key || !building_type_key || !new_house_key) return 0;
    auto found = building_factory_origins().find(building_key);
    if (found == building_factory_origins().end()) return 0;
    if (!yr_ext_ini_bool((void *)building_type_key, "FactoryOwners.Permanent", 0)) return 0;
    house_factory_plans()[new_house_key] |= (std::uint32_t(1) << found->second);
    return 1;
}

void yr_ext_building_factory_owner_forget(void *building_key)
{
    if (building_key) building_factory_origins().erase(building_key);
}

unsigned int yr_ext_house_factory_plan_mask(void const *house_key)
{
    if (!house_key) return 0;
    auto found = house_factory_plans().find((void *)house_key);
    return found == house_factory_plans().end() ? 0u : found->second;
}

int yr_ext_building_steal_tech(void const *building_type_key, void *house_key)
{
    if (!ext_enabled() || !building_type_key || !house_key ||
        !yr_ext_ini_bool((void *)building_type_key, "SpyEffect.Custom", 0) ||
        !yr_ext_ini_has(building_type_key, "SpyEffect.StolenTechIndex")) return 0;
    std::vector<int> indices;
    bool disabled = false;
    if (!yr_ext::parse_stolen_tech_indices(
            yr_ext_ini_string(building_type_key, "SpyEffect.StolenTechIndex"), indices, disabled)) {
        static std::set<void const *> warned;
        if (warned.insert(building_type_key).second)
            fprintf(stderr, "yr-ext: type@%p: unsupported SpyEffect.StolenTechIndex input; unknown or malformed entries are masked\n",
                    building_type_key);
        return -1;
    }
    if (disabled) return 0;
    int marked = 0;
    for (int index : indices) marked += yr_ext_house_mark_stolen_tech(house_key, index);
    return marked;
}

int yr_ext_ini_int(void *type_key, char const *key, int fallback)
{
    char const *text = yr_ext_ini_string(type_key, key);
    return *text ? yr_ext::parse_int(text, fallback) : fallback;
}

double yr_ext_ini_double(void *type_key, char const *key, double fallback)
{
    char const *text = yr_ext_ini_string(type_key, key);
    return *text ? yr_ext::parse_double(text, fallback) : fallback;
}

int yr_ext_ini_bool(void *type_key, char const *key, int fallback)
{
    char const *text = yr_ext_ini_string(type_key, key);
    return *text ? (yr_ext::parse_bool(text, fallback != 0) ? 1 : 0) : fallback;
}

void yr_ext_radsite_set_type(void *site, void const *weapon_type, void *house, void *invoker)
{
    if (!ext_enabled() || !site || !weapon_type) return;
    auto found = weapon_rad_types().find(weapon_type);
    if (found == weapon_rad_types().end()) return;
    RadSiteState &state = rad_sites()[site];
    if (state.type < 0) state.type = found->second;
    yr_ext::RadType const *type = site_rad_type(site);
    if (!type) return;
    if (type->has_owner && state.house != house) state.house = house;
    if (type->has_invoker && state.invoker != invoker) state.invoker = invoker;
}

void yr_ext_radsite_forget(void *site)
{
    if (!site) return;
    rad_sites().erase(site);
    std::uintptr_t key = (std::uintptr_t)site;
    for (auto it = rad_cells().begin(); it != rad_cells().end();) {
        std::vector<yr_ext::RadSiteLevel> &entries = it->second;
        entries.erase(std::remove_if(entries.begin(), entries.end(),
                                     [key](yr_ext::RadSiteLevel const &item) { return item.site == key; }),
                      entries.end());
        if (entries.empty()) it = rad_cells().erase(it);
        else ++it;
    }
}

void yr_ext_radsite_track_extra(void *site, void *cell, void *primary)
{
    if (!site || !cell) return;
    std::vector<void *> &sites = rad_cell_sites()[cell];
    if (sites.empty() && primary) sites.push_back(primary);
    if (std::find(sites.begin(), sites.end(), site) == sites.end()) sites.push_back(site);
}

void *yr_ext_radsite_forget_extra(void *site, void **cell)
{
    if (cell) *cell = nullptr;
    if (!site) return nullptr;
    for (auto it = rad_cell_sites().begin(); it != rad_cell_sites().end(); ++it) {
        std::vector<void *> &sites = it->second;
        auto found = std::find(sites.begin(), sites.end(), site);
        if (found == sites.end()) continue;
        sites.erase(found);
        if (cell) *cell = it->first;
        void *front = sites.empty() ? nullptr : sites.front();
        if (sites.empty()) rad_cell_sites().erase(it);
        return front;
    }
    return nullptr;
}

int yr_ext_radsite_level_delay(void *site, int fallback)
{
    if (!ext_enabled()) return fallback;
    yr_ext::RadType const *type = site_rad_type(site);
    return type && type->level_delay > 0 ? type->level_delay : fallback;
}

int yr_ext_radsite_light_delay(void *site, int fallback)
{
    if (!ext_enabled()) return fallback;
    yr_ext::RadType const *type = site_rad_type(site);
    return type && type->light_delay > 0 ? type->light_delay : fallback;
}

int yr_ext_radsite_duration_multiple(void *site, int fallback)
{
    if (!ext_enabled()) return fallback;
    yr_ext::RadType const *type = site_rad_type(site);
    return type && type->duration_multiple > 0 ? type->duration_multiple : fallback;
}

void yr_ext_radsite_activate_color(void *site, int *red, int *green, int *blue,
                                   double *light_factor, double *tint_factor)
{
    if (!ext_enabled()) return;
    yr_ext::RadType const *type = site_rad_type(site);
    if (!type) return;
    if (red) *red = type->red;
    if (green) *green = type->green;
    if (blue) *blue = type->blue;
    if (light_factor) *light_factor = type->light_factor;
    if (tint_factor) *tint_factor = type->tint_factor;
}

void yr_ext_radsite_update(void *site, void *cell, int phase, int level)
{
    if (!ext_enabled() || !site || !cell) return;
    auto found = rad_sites().find(site);
    if (found == rad_sites().end() || found->second.type < 0) return;
    yr_ext::Enumerable<yr_ext::RadType> &types = yr_ext::registries().rad_types;
    if ((size_t)found->second.type >= types.size()) return;
    yr_ext::RadType const &type = types.at((size_t)found->second.type);
    yr_ext::RadPhase which = phase == 0 ? yr_ext::RadPhase::Radiate
                            : phase == 1 ? yr_ext::RadPhase::Deactivate
                                         : yr_ext::RadPhase::Decrease;
    std::vector<yr_ext::RadSiteLevel> &entries = rad_cells()[cell];
    yr_ext::rad_update_levels(entries, (std::uintptr_t)site, found->second.type, which, level, type.level_max);
    if (entries.empty()) rad_cells().erase(cell);
}

void yr_ext_radsite_decrease(void *site, void *cell, double amount, int level_steps,
                             int rad_time_left, int fallback_delay)
{
    if (!ext_enabled() || !site || !cell || level_steps <= 0) return;
    auto found = rad_sites().find(site);
    if (found == rad_sites().end() || found->second.type < 0) return;
    yr_ext::Enumerable<yr_ext::RadType> &types = yr_ext::registries().rad_types;
    if ((size_t)found->second.type >= types.size()) return;
    yr_ext::RadType const &type = types.at((size_t)found->second.type);
    int delay = type.level_delay > 0 ? type.level_delay : fallback_delay;
    int step_count = delay > 0 ? rad_time_left / delay : 0;
    int level = (int)(amount / level_steps * step_count);
    std::vector<yr_ext::RadSiteLevel> &entries = rad_cells()[cell];
    yr_ext::rad_update_levels(entries, (std::uintptr_t)site, found->second.type,
                              yr_ext::RadPhase::Decrease, level, type.level_max);
    if (entries.empty()) rad_cells().erase(cell);
}

int yr_ext_radsite_damage(void *cell, int frame, yr_ext_rad_apply_fn apply, void *context)
{
    if (!ext_enabled() || !cell) return 0;
    auto found = rad_cells().find(cell);
    if (found == rad_cells().end() || found->second.empty()) return 0;

    yr_ext::RadDefaults const &defaults = yr_ext::registries().rad_defaults;
    yr_ext::Enumerable<yr_ext::RadType> &types = yr_ext::registries().rad_types;
    std::vector<yr_ext::RadContribution> contributions;
    for (yr_ext::RadSiteLevel const &entry : found->second) {
        if ((size_t)entry.type >= types.size()) continue;
        yr_ext::RadType const &type = types.at((size_t)entry.type);
        if (!find_warhead(type.warhead)) continue;
        int delay = defaults.use_global_application_delay ? defaults.application_delay : type.application_delay;
        if (delay == 0 || frame % delay) continue;
        contributions.push_back(yr_ext::RadContribution{entry.type, entry.level, entry.site});
    }
    if (contributions.empty()) return 1;   // typed radiation here: the engine's damage is skipped

    std::vector<yr_ext::RadTypeLimit> limits;
    limits.reserve(types.size());
    for (size_t i = 0; i < types.size(); ++i)
        limits.push_back(yr_ext::RadTypeLimit{types.at(i).level_max, types.at(i).level_factor});

    std::vector<yr_ext::RadDamageHit> distributed = yr_ext::rad_distribute(contributions, limits);
    for (yr_ext::RadDamageHit const &hit : distributed) {
        if ((size_t)hit.type >= types.size()) continue;
        void *warhead = find_warhead(types.at((size_t)hit.type).warhead);
        if (!warhead) continue;
        void *house = nullptr;
        void *invoker = nullptr;
        auto site = rad_sites().find((void *)hit.site);
        if (site != rad_sites().end()) {
            house = site->second.house;
            invoker = site->second.invoker;
        }
        if (apply) apply(context, hit.type, hit.damage, warhead, house, invoker);
    }
    return 1;
}
