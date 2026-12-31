// SPDX-License-Identifier: GPL-3.0-or-later
// Persistence of the extension layer's per-object state (AttachEffect stacks and
// shields) as a versioned, self-describing byte stream (docs/PHOBOS-PERSISTENCE.md).
//
// Extension state lives in pointer-keyed side tables (yr_ext_host.cpp), because
// the engine's saved classes keep their original layout and save format. Those
// pointers cannot be persisted: after a load every object has a different
// address, and a freed address can be reused by an unrelated object. The stream
// therefore keys each record by a stable id the caller supplies and names every
// type; a load resolves the names against the registries (yr_ext_registry.hpp)
// and finds the objects by id. Nothing raw is ever written.
//
// Format (little-endian, no struct images, no padding):
//
//   header (20 bytes)
//     0  u32 magic            kSaveMagic
//     4  u16 container        kSaveContainerVersion
//     6  u16 profile          SaveProfile::id
//     8  u16 revision         SaveProfile::revision
//     10 u16 flags            reserved, 0
//     12 u32 payload size     bytes after the header
//     16 u32 checksum         CRC-32 of bytes [0,16) then the payload
//   payload
//     u32 object count
//     per object:
//       u64 id
//       u16 owner type name length, bytes   (may be 0: not recorded)
//       u16 effect count
//         per effect: u16 type name length, bytes; i32 remaining frames
//       u8  shield present (0/1)
//         when 1: u16 type name length, bytes; i32 current points; i32 cooldown
//
// Every count and length is bounded before it is used (SaveLimits), the whole
// stream is checksummed, and a record is rejected when its id repeats or a type
// name no longer exists. A load decodes into a staging state and only touches
// the tables once every record resolved: a failed load changes nothing.
//
// Pure C++ (no game headers), host-tested by tests/yr_ext_save_test.cpp.
// Header-only like the rest of the pure layer: yr/glue/*.cpp are compiled into
// the YR units' glue with the VC6 headers, where libc++ does not build, so this
// code is included from the host side (port/src) and the tests instead.
#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "yr_attacheffect.hpp"
#include "yr_ext_map.hpp"
#include "yr_ext_registry.hpp"
#include "yr_shield.hpp"

namespace yr_ext {

// ---- the stream's identity ---------------------------------------------------------

inline constexpr std::uint32_t kSaveMagic = 0x31584559;   // "YEX1" little-endian
inline constexpr std::uint16_t kSaveContainerVersion = 3;
inline constexpr std::uint16_t kSaveContainerPreviousVersion = 2;
inline constexpr std::uint16_t kSaveContainerLegacyVersion = 1;
inline constexpr std::size_t kSaveHeaderSize = 20;

// A save profile is one set of persisted state with its own revision. The
// revision is bumped whenever a field is added, removed or reinterpreted, so a
// stream from another layout is rejected instead of misread (a stream carries
// the profile and revision it was written with, and a load requires both).
struct SaveProfile {
    std::uint16_t id = 0;
    std::uint16_t revision = 0;
};

inline bool operator==(SaveProfile const &a, SaveProfile const &b)
{
    return a.id == b.id && a.revision == b.revision;
}
inline bool operator!=(SaveProfile const &a, SaveProfile const &b) { return !(a == b); }

// Profile 1: per-techno AttachEffect stacks and shields.
inline constexpr SaveProfile kAttachEffectShieldProfile{1, 1};

// Decode bounds. The defaults fit any real scenario many times over while
// keeping a corrupt count from allocating or looping unboundedly.
struct SaveLimits {
    std::uint32_t max_objects = 65536;
    std::uint32_t max_effects = 256;             // per object
    std::uint32_t max_name = 96;                 // bytes of one type name
    std::uint32_t max_stream = 64u * 1024u * 1024u;
};

// ---- the saved state ---------------------------------------------------------------

// One attached effect: its type name and the frames left (negative: no limit).
struct SavedEffect {
    std::string type;
    int remaining = 0;
};

// One object's shield; absent when the object had none.
struct SavedShield {
    bool present = false;
    std::string type;
    int current = 0;
    int cooldown = 0;
};

// One techno's extension state. id is the caller's stable identity (not an
// address); owner_type is the TechnoType's name, recorded for a load's check.
struct SavedObject {
    std::uint64_t id = 0;
    std::string owner_type;
    std::vector<SavedEffect> effects;   // in stack order
    SavedShield shield;
};

struct SavedState {
    std::vector<SavedObject> objects;   // in id order when made by snapshot()
    struct HouseStolenTech {
        std::uint64_t id = 0;
        std::uint32_t mask = 0;
        std::uint32_t factory_plans = 0;
    };
    struct FactoryOwner {
        std::uint64_t id = 0;
        std::uint8_t initial_owner = 0;
    };
    std::vector<HouseStolenTech> houses;
    std::vector<FactoryOwner> factories;
};

// ---- errors -----------------------------------------------------------------------

enum class SaveError {
    none,
    bad_magic,
    container_version,
    profile,
    profile_revision,
    bad_flags,
    stream_limit,
    truncated,
    trailing_data,
    checksum,
    object_limit,
    effect_limit,
    name_limit,
    duplicate_id,
    bad_value,
    unknown_effect,
    unknown_shield,
    object_not_found,
    effects_not_restorable,
    owner_mismatch,
};

inline char const *save_error_text(SaveError error)
{
    switch (error) {
    case SaveError::none: return "ok";
    case SaveError::bad_magic: return "not an extension save block";
    case SaveError::container_version: return "unsupported save block version";
    case SaveError::profile: return "save block for another profile";
    case SaveError::profile_revision: return "save block from another revision";
    case SaveError::bad_flags: return "unsupported save block flags";
    case SaveError::stream_limit: return "save block over the size limit";
    case SaveError::truncated: return "truncated save block";
    case SaveError::trailing_data: return "trailing bytes after the save block";
    case SaveError::checksum: return "save block checksum mismatch";
    case SaveError::object_limit: return "too many saved objects";
    case SaveError::effect_limit: return "too many saved effects on one object";
    case SaveError::name_limit: return "saved type name too long";
    case SaveError::duplicate_id: return "duplicate saved object id";
    case SaveError::bad_value: return "invalid saved value";
    case SaveError::unknown_effect: return "unknown AttachEffect type";
    case SaveError::unknown_shield: return "unknown shield type";
    case SaveError::object_not_found: return "saved object no longer exists";
    case SaveError::effects_not_restorable: return "saved effect stack does not fit the current rules";
    case SaveError::owner_mismatch: return "saved object has another techno type";
    }
    return "unknown error";
}

// ---- the live tables --------------------------------------------------------------

// The host's side tables, by reference (yr_ext_host.cpp owns them): no copy and
// no second registry. types is the type each techno currently is, keyed by the
// object's pointer (read for owner_type, never written by a load: the engine's
// own init sets it when the loaded object is created).
struct SideTables {
    ExtMap<void *, AttachEffectList> &effects;
    ExtMap<void *, Shield> &shields;
    std::unordered_map<void *, void const *> &types;
};

// Stable identities. id_of must give each live object a value that is the same
// across a save and the load of that save and unique among the objects that
// carry extension state (the engine's AbstractClass::Fetch_ID is one such id).
using IdOf = std::function<std::uint64_t(void *)>;
// The TechnoType name of a live object (the host knows type names only at the
// engine call sites; optional, an empty name is written when absent).
using TypeNameOf = std::function<std::string(void *)>;
// The live object a saved id names, or null when it no longer exists.
using ObjectOf = std::function<void *(std::uint64_t)>;
// The live object's TechnoType name (optional; enables the owner check).
using LiveTypeNameOf = std::function<std::string(void *)>;

struct SaveContext {
    IdOf id_of;
    TypeNameOf type_name_of;
};

struct LoadContext {
    ObjectOf object_of;
    LiveTypeNameOf type_name_of;
};

// ---- byte helpers (public so a test can build a hostile stream) --------------------

inline std::uint32_t crc32(std::uint8_t const *data, std::size_t size, std::uint32_t seed = 0)
{
    std::uint32_t crc = ~seed;
    for (std::size_t at = 0; at < size; ++at) {
        crc ^= data[at];
        for (int bit = 0; bit < 8; ++bit) crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
    }
    return ~crc;
}

namespace detail {

class SaveWriter {
public:
    void u8(std::uint8_t value) { bytes_.push_back(value); }
    void u16(std::uint16_t value) { u8((std::uint8_t)(value & 0xFF)); u8((std::uint8_t)(value >> 8)); }
    void u32(std::uint32_t value) { u16((std::uint16_t)(value & 0xFFFF)); u16((std::uint16_t)(value >> 16)); }
    void u64(std::uint64_t value) { u32((std::uint32_t)value); u32((std::uint32_t)(value >> 32)); }
    void i32(int value) { u32((std::uint32_t)value); }
    void name(std::string const &text)
    {
        u16((std::uint16_t)text.size());
        bytes_.insert(bytes_.end(), text.begin(), text.end());
    }
    void append(std::vector<std::uint8_t> const &bytes) { bytes_.insert(bytes_.end(), bytes.begin(), bytes.end()); }
    std::vector<std::uint8_t> &bytes() { return bytes_; }

private:
    std::vector<std::uint8_t> bytes_;
};

// Bounds-checked reads: every read fails (leaving the reader's position alone)
// rather than running past the buffer.
class SaveReader {
public:
    SaveReader(std::uint8_t const *data, std::size_t size) : data_(data), size_(size) {}
    bool u8(std::uint8_t &value)
    {
        if (remaining() < 1) return false;
        value = data_[at_++];
        return true;
    }
    bool u16(std::uint16_t &value)
    {
        std::uint8_t low = 0, high = 0;
        if (!u8(low) || !u8(high)) return false;
        value = (std::uint16_t)(low | (high << 8));
        return true;
    }
    bool u32(std::uint32_t &value)
    {
        std::uint16_t low = 0, high = 0;
        if (!u16(low) || !u16(high)) return false;
        value = (std::uint32_t)low | ((std::uint32_t)high << 16);
        return true;
    }
    bool u64(std::uint64_t &value)
    {
        std::uint32_t low = 0, high = 0;
        if (!u32(low) || !u32(high)) return false;
        value = (std::uint64_t)low | ((std::uint64_t)high << 32);
        return true;
    }
    bool i32(int &value)
    {
        std::uint32_t raw = 0;
        if (!u32(raw)) return false;
        value = (int)raw;
        return true;
    }
    // A u16-length-prefixed name, bounded before it is read.
    SaveError name(std::string &out, std::uint32_t max_name)
    {
        std::uint16_t length = 0;
        if (!u16(length)) return SaveError::truncated;
        if (length > max_name) return SaveError::name_limit;
        if (length > remaining()) return SaveError::truncated;
        out.assign((char const *)data_ + at_, length);
        at_ += length;
        return SaveError::none;
    }
    std::size_t remaining() const { return size_ - at_; }
    bool at_end() const { return at_ == size_; }

private:
    std::uint8_t const *data_;
    std::size_t size_;
    std::size_t at_ = 0;
};

}  // namespace detail

// ---- encode -----------------------------------------------------------------------

// Serializes the state. Fails (and leaves out empty) when a record cannot be
// represented: too many objects/effects, a name over the limit, an empty type
// name, a negative shield value.
inline SaveError encode(SavedState const &state, std::vector<std::uint8_t> &out,
                        SaveProfile profile = kAttachEffectShieldProfile, SaveLimits const &limits = SaveLimits{})
{
    out.clear();
    if (state.objects.size() > limits.max_objects || state.objects.size() > 0xFFFFFFFFu) return SaveError::object_limit;

    detail::SaveWriter payload;
    payload.u32((std::uint32_t)state.objects.size());
    for (SavedObject const &object : state.objects) {
        if (object.effects.size() > limits.max_effects || object.effects.size() > 0xFFFFu) return SaveError::effect_limit;
        payload.u64(object.id);
        if (object.owner_type.size() > limits.max_name || object.owner_type.size() > 0xFFFFu) return SaveError::name_limit;
        payload.name(object.owner_type);
        payload.u16((std::uint16_t)object.effects.size());
        for (SavedEffect const &effect : object.effects) {
            if (effect.type.empty()) return SaveError::bad_value;
            if (effect.type.size() > limits.max_name || effect.type.size() > 0xFFFFu) return SaveError::name_limit;
            payload.name(effect.type);
            payload.i32(effect.remaining);
        }
        payload.u8(object.shield.present ? 1 : 0);
        if (object.shield.present) {
            if (object.shield.type.empty()) return SaveError::bad_value;
            if (object.shield.type.size() > limits.max_name || object.shield.type.size() > 0xFFFFu) return SaveError::name_limit;
            if (object.shield.current < 0 || object.shield.cooldown < 0) return SaveError::bad_value;
            payload.name(object.shield.type);
            payload.i32(object.shield.current);
            payload.i32(object.shield.cooldown);
        }
    }
    if (state.houses.size() > 64) return SaveError::object_limit;
    payload.u32((std::uint32_t)state.houses.size());
    std::set<std::uint64_t> house_ids;
    for (SavedState::HouseStolenTech const &house : state.houses) {
        if (!house.id || (!house.mask && !house.factory_plans) || !house_ids.insert(house.id).second) return SaveError::bad_value;
        payload.u64(house.id);
        payload.u32(house.mask);
        payload.u32(house.factory_plans);
    }
    if (state.factories.size() > limits.max_objects) return SaveError::object_limit;
    payload.u32((std::uint32_t)state.factories.size());
    std::set<std::uint64_t> factory_ids;
    for (SavedState::FactoryOwner const &factory : state.factories) {
        if (!factory.id || factory.initial_owner >= 32 || !factory_ids.insert(factory.id).second) return SaveError::bad_value;
        payload.u64(factory.id);
        payload.u8(factory.initial_owner);
    }

    detail::SaveWriter header;
    header.u32(kSaveMagic);
    header.u16(kSaveContainerVersion);
    header.u16(profile.id);
    header.u16(profile.revision);
    header.u16(0);
    header.u32((std::uint32_t)payload.bytes().size());
    std::uint32_t sum = crc32(header.bytes().data(), header.bytes().size());
    sum = crc32(payload.bytes().data(), payload.bytes().size(), sum);
    header.u32(sum);
    out = header.bytes();
    out.insert(out.end(), payload.bytes().begin(), payload.bytes().end());
    return SaveError::none;
}

// ---- decode -----------------------------------------------------------------------

// Parses and validates the stream into out. On failure out is untouched (the
// result is built separately and assigned at the end).
inline SaveError decode(std::uint8_t const *data, std::size_t size, SavedState &out,
                        SaveLimits const &limits = SaveLimits{}, SaveProfile profile = kAttachEffectShieldProfile)
{
    if (!data && size) return SaveError::truncated;
    if (size < kSaveHeaderSize) return SaveError::truncated;

    detail::SaveReader header(data, size);
    std::uint32_t magic = 0;
    std::uint16_t container = 0, profile_id = 0, revision = 0, flags = 0;
    std::uint32_t payload_size = 0, checksum = 0;
    header.u32(magic);
    header.u16(container);
    header.u16(profile_id);
    header.u16(revision);
    header.u16(flags);
    header.u32(payload_size);
    header.u32(checksum);
    if (magic != kSaveMagic) return SaveError::bad_magic;
    if (container != kSaveContainerVersion && container != kSaveContainerPreviousVersion &&
        container != kSaveContainerLegacyVersion) return SaveError::container_version;
    if (profile_id != profile.id) return SaveError::profile;
    if (revision != profile.revision) return SaveError::profile_revision;
    if (flags != 0) return SaveError::bad_flags;
    if (payload_size > limits.max_stream) return SaveError::stream_limit;
    if (header.remaining() < payload_size) return SaveError::truncated;
    if (header.remaining() > payload_size) return SaveError::trailing_data;
    std::uint32_t actual = crc32(data, kSaveHeaderSize - 4);
    actual = crc32(data + kSaveHeaderSize, payload_size, actual);
    if (actual != checksum) return SaveError::checksum;

    detail::SaveReader payload(data + kSaveHeaderSize, payload_size);
    SavedState result;
    std::uint32_t count = 0;
    if (!payload.u32(count)) return SaveError::truncated;
    if (count > limits.max_objects) return SaveError::object_limit;
    result.objects.reserve(count);
    std::set<std::uint64_t> ids;
    for (std::uint32_t i = 0; i < count; ++i) {
        SavedObject object;
        if (!payload.u64(object.id)) return SaveError::truncated;
        if (!ids.insert(object.id).second) return SaveError::duplicate_id;
        SaveError error = payload.name(object.owner_type, limits.max_name);
        if (error != SaveError::none) return error;
        std::uint16_t effect_count = 0;
        if (!payload.u16(effect_count)) return SaveError::truncated;
        if (effect_count > limits.max_effects) return SaveError::effect_limit;
        object.effects.reserve(effect_count);
        for (std::uint16_t e = 0; e < effect_count; ++e) {
            SavedEffect effect;
            error = payload.name(effect.type, limits.max_name);
            if (error != SaveError::none) return error;
            if (effect.type.empty()) return SaveError::bad_value;
            if (!payload.i32(effect.remaining)) return SaveError::truncated;
            object.effects.push_back(std::move(effect));
        }
        std::uint8_t has_shield = 0;
        if (!payload.u8(has_shield)) return SaveError::truncated;
        if (has_shield > 1) return SaveError::bad_value;
        if (has_shield) {
            object.shield.present = true;
            error = payload.name(object.shield.type, limits.max_name);
            if (error != SaveError::none) return error;
            if (object.shield.type.empty()) return SaveError::bad_value;
            if (!payload.i32(object.shield.current) || !payload.i32(object.shield.cooldown)) return SaveError::truncated;
            if (object.shield.current < 0 || object.shield.cooldown < 0) return SaveError::bad_value;
        }
        result.objects.push_back(std::move(object));
    }
    if (container == kSaveContainerVersion || container == kSaveContainerPreviousVersion) {
        std::uint32_t house_count = 0;
        if (!payload.u32(house_count)) return SaveError::truncated;
        if (house_count > 64) return SaveError::object_limit;
        std::set<std::uint64_t> house_ids;
        result.houses.reserve(house_count);
        for (std::uint32_t i = 0; i < house_count; ++i) {
            SavedState::HouseStolenTech house;
            if (!payload.u64(house.id) || !payload.u32(house.mask)) return SaveError::truncated;
            if (container == kSaveContainerVersion && !payload.u32(house.factory_plans)) return SaveError::truncated;
            if (!house.id || (!house.mask && !house.factory_plans) || !house_ids.insert(house.id).second) return SaveError::bad_value;
            result.houses.push_back(house);
        }
        if (container == kSaveContainerVersion) {
            std::uint32_t factory_count = 0;
            if (!payload.u32(factory_count)) return SaveError::truncated;
            if (factory_count > limits.max_objects) return SaveError::object_limit;
            std::set<std::uint64_t> factory_ids;
            result.factories.reserve(factory_count);
            for (std::uint32_t i = 0; i < factory_count; ++i) {
                SavedState::FactoryOwner factory;
                if (!payload.u64(factory.id) || !payload.u8(factory.initial_owner)) return SaveError::truncated;
                if (!factory.id || factory.initial_owner >= 32 || !factory_ids.insert(factory.id).second) return SaveError::bad_value;
                result.factories.push_back(factory);
            }
        }
    }
    if (!payload.at_end()) return SaveError::trailing_data;
    out = std::move(result);
    return SaveError::none;
}

inline SaveError decode(std::vector<std::uint8_t> const &stream, SavedState &out,
                        SaveLimits const &limits = SaveLimits{}, SaveProfile profile = kAttachEffectShieldProfile)
{
    return decode(stream.data(), stream.size(), out, limits, profile);
}

// ---- snapshot (the live tables -> a state) -----------------------------------------

// Every live object that carries extension state, in id order (so the stream is
// deterministic whatever the tables' internal layout). Fails on a repeated id:
// two objects with one id cannot be told apart by a load.
inline SaveError snapshot(SideTables const &tables, SaveContext const &context, SavedState &out)
{
    std::map<std::uint64_t, void *> objects;
    SaveError error = SaveError::none;
    auto note = [&](void *object) {
        if (error != SaveError::none) return;
        std::uint64_t id = context.id_of ? context.id_of(object) : 0;
        // One object may hold both effects and a shield: it is one record.
        // Only two different objects sharing an id are an error.
        auto inserted = objects.emplace(id, object);
        if (!inserted.second && inserted.first->second != object) error = SaveError::duplicate_id;
    };
    tables.effects.each([&](void *object, AttachEffectList const &list) {
        if (list.count()) note(object);
    });
    tables.shields.each([&](void *object, Shield const &shield) {
        if (shield.type) note(object);
    });
    if (error != SaveError::none) return error;

    SavedState result;
    result.objects.reserve(objects.size());
    for (auto const &entry : objects) {
        SavedObject object;
        object.id = entry.first;
        if (AttachEffectList *list = tables.effects.find(entry.second)) {
            for (int i = 0; i < list->count(); ++i) {
                AttachedEffect const &effect = list->at(i);
                object.effects.push_back(SavedEffect{effect.type ? effect.type->name : std::string(), effect.remaining});
            }
        }
        if (Shield *shield = tables.shields.find(entry.second)) {
            if (shield->type) {
                object.shield.present = true;
                object.shield.type = shield->type->name;
                object.shield.current = shield->current;
                object.shield.cooldown = shield->cooldown;
            }
        }
        if (context.type_name_of) {
            auto type = tables.types.find(entry.second);
            if (type != tables.types.end() && type->second) object.owner_type = context.type_name_of(entry.second);
        }
        result.objects.push_back(std::move(object));
    }
    out = std::move(result);
    return SaveError::none;
}

// ---- apply (a state -> the live tables) --------------------------------------------

struct LoadResult {
    SaveError error = SaveError::none;
    std::uint32_t objects = 0;   // records applied
    std::uint32_t effects = 0;   // attached effects applied
};

// Resolves and stages every record first (object by id, types by name, the
// effect stack rebuilt through the model's own attach rules and verified), and
// only then writes the tables: any error leaves them exactly as they were.
// Records replace the state of their object; entries for objects the stream
// does not name are left alone (the scenario lifecycle clears them).
inline LoadResult apply(SavedState const &state, SideTables const &tables, LoadContext const &context)
{
    LoadResult result;

    struct Staged {
        void *object;
        bool has_effects;
        AttachEffectList effects;
        int effect_count;
        bool has_shield;
        Shield shield;
    };
    std::vector<Staged> staged;
    staged.reserve(state.objects.size());
    std::set<void *> seen;

    for (SavedObject const &saved : state.objects) {
        void *object = context.object_of ? context.object_of(saved.id) : nullptr;
        if (!object) {
            result.error = SaveError::object_not_found;
            return result;
        }
        if (!seen.insert(object).second) {
            result.error = SaveError::duplicate_id;
            return result;
        }
        if (context.type_name_of && !saved.owner_type.empty()) {
            std::string live = context.type_name_of(object);
            if (!live.empty() && !same_name(live, saved.owner_type)) {
                result.error = SaveError::owner_mismatch;
                return result;
            }
        }
        Staged stage{object, false, AttachEffectList{}, 0, false, Shield{}};
        for (SavedEffect const &effect : saved.effects) {
            AttachEffectType const *type = registries().attach_effects.find(effect.type);
            if (!type) {
                result.error = SaveError::unknown_effect;
                return result;
            }
            stage.effects.attach(type, effect.remaining);
            int index = stage.effect_count;
            if (stage.effects.count() != index + 1 || stage.effects.at(index).type != type ||
                stage.effects.at(index).remaining != effect.remaining) {
                // The current rules would not rebuild the saved stack (a type's
                // cap or group changed): refuse rather than restore something else.
                result.error = SaveError::effects_not_restorable;
                return result;
            }
            ++stage.effect_count;
        }
        stage.has_effects = stage.effect_count > 0;
        if (saved.shield.present) {
            ShieldType const *type = registries().shield_types.find(saved.shield.type);
            if (!type) {
                result.error = SaveError::unknown_shield;
                return result;
            }
            stage.has_shield = true;
            stage.shield.type = type;
            stage.shield.current = saved.shield.current;
            stage.shield.cooldown = saved.shield.cooldown;
        }
        staged.push_back(std::move(stage));
    }

    for (Staged &stage : staged) {
        if (stage.has_effects) {
            tables.effects.find_or_make(stage.object) = std::move(stage.effects);
            result.effects += (std::uint32_t)stage.effect_count;
        } else {
            tables.effects.erase(stage.object);
        }
        if (stage.has_shield) {
            tables.shields.find_or_make(stage.object) = stage.shield;
        } else {
            tables.shields.erase(stage.object);
        }
        ++result.objects;
    }
    return result;
}

// Decode then apply: the whole stream is validated before the tables change.
inline LoadResult load(std::vector<std::uint8_t> const &stream, SideTables const &tables, LoadContext const &context,
                       SaveLimits const &limits = SaveLimits{}, SaveProfile profile = kAttachEffectShieldProfile)
{
    LoadResult result;
    SavedState state;
    result.error = decode(stream, state, limits, profile);
    if (result.error != SaveError::none) return result;
    return apply(state, tables, context);
}

}  // namespace yr_ext
