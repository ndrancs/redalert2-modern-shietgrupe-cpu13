// SPDX-License-Identifier: GPL-3.0-or-later
// Host regression test for yr/glue/yr_ext_save.hpp (the extension layer's
// persistence stream): a round trip, every rejection path, and the guarantee
// that a failed load leaves the live tables untouched. CI compiles it with g++.
#include "../yr/glue/yr_ext_save.hpp"

#include <cstdint>
#include <cstdio>
#include <map>
#include <string>
#include <vector>

namespace {

int failures = 0;
#define CHECK(condition)                                                                 \
    do {                                                                                 \
        if (!(condition)) {                                                              \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition);     \
            ++failures;                                                                  \
        }                                                                                \
    } while (0)

using namespace yr_ext;

// ---- fixtures ---------------------------------------------------------------------

// The host's three side tables in a test.
struct Tables {
    ExtMap<void *, AttachEffectList> effects;
    ExtMap<void *, Shield> shields;
    std::unordered_map<void *, void const *> types;
    SideTables view() { return SideTables{effects, shields, types}; }
};

// The engine's objects in a test: opaque addresses, each with a stable id (the
// addresses differ between a "save" and its "load", as they do in the game).
struct Objects {
    std::map<void *, std::uint64_t> ids;
    std::map<std::uint64_t, void *> by_id;
    std::map<void *, std::string> type_names;

    void *add(void *object, std::uint64_t id, char const *type_name = "")
    {
        ids[object] = id;
        by_id[id] = object;
        type_names[object] = type_name;
        return object;
    }
    SaveContext save_context() const
    {
        return SaveContext{[this](void *object) { return ids.at(object); }, {}};
    }
    LoadContext load_context() const
    {
        return LoadContext{[this](std::uint64_t id) -> void * {
                               auto at = by_id.find(id);
                               return at == by_id.end() ? nullptr : at->second;
                           },
                           [this](void *object) { return type_names.at(object); }};
    }
};

AttachEffectType &effect_type(char const *name, int duration, int max_stack = 1, int group = -1,
                              double firepower = 1.0, double armor = 1.0)
{
    AttachEffectType &type = registries().attach_effects.find_or_create(name);
    type.duration = duration;
    type.max_stack = max_stack;
    type.group = group;
    type.firepower = firepower;
    type.armor = armor;
    return type;
}

ShieldType &shield_type(char const *name, int strength, double armor = 1.0, int respawn = 0)
{
    ShieldType &type = registries().shield_types.find_or_create(name);
    type.strength = strength;
    type.armor = armor;
    type.respawn = respawn;
    return type;
}

void clear_registries()
{
    registries().attach_effects.clear();
    registries().shield_types.clear();
}

// A payload written field by field: a hostile stream is built from these.
struct Payload {
    std::vector<std::uint8_t> bytes;
    Payload &u8(std::uint8_t value)
    {
        bytes.push_back(value);
        return *this;
    }
    Payload &u16(std::uint16_t value)
    {
        u8((std::uint8_t)(value & 0xFF));
        u8((std::uint8_t)(value >> 8));
        return *this;
    }
    Payload &u32(std::uint32_t value)
    {
        u16((std::uint16_t)(value & 0xFFFF));
        u16((std::uint16_t)(value >> 16));
        return *this;
    }
    Payload &u64(std::uint64_t value)
    {
        u32((std::uint32_t)value);
        u32((std::uint32_t)(value >> 32));
        return *this;
    }
    Payload &i32(int value) { return u32((std::uint32_t)value); }
    Payload &name(std::string const &text)
    {
        u16((std::uint16_t)text.size());
        bytes.insert(bytes.end(), text.begin(), text.end());
        return *this;
    }
};

// A well-formed container around an arbitrary payload (checksum recomputed), so
// each test can corrupt exactly one thing.
std::vector<std::uint8_t> make_stream(std::vector<std::uint8_t> const &payload,
                                     SaveProfile profile = kAttachEffectShieldProfile,
                                     std::uint16_t container = kSaveContainerLegacyVersion,
                                     std::uint16_t flags = 0)
{
    std::vector<std::uint8_t> bytes;
    auto u16 = [&](std::uint16_t v) {
        bytes.push_back((std::uint8_t)(v & 0xFF));
        bytes.push_back((std::uint8_t)(v >> 8));
    };
    auto u32 = [&](std::uint32_t v) {
        u16((std::uint16_t)(v & 0xFFFF));
        u16((std::uint16_t)(v >> 16));
    };
    u32(kSaveMagic);
    u16(container);
    u16(profile.id);
    u16(profile.revision);
    u16(flags);
    u32((std::uint32_t)payload.size());
    std::uint32_t sum = crc32(bytes.data(), bytes.size());
    sum = crc32(payload.data(), payload.size(), sum);
    u32(sum);
    bytes.insert(bytes.end(), payload.begin(), payload.end());
    return bytes;
}

// One object record with no effects and no shield.
Payload &plain_object(Payload &payload, std::uint64_t id)
{
    payload.u64(id);
    payload.name("");
    payload.u16(0);
    payload.u8(0);
    return payload;
}

// ---- tests ------------------------------------------------------------------------

// What a save writes and a load puts back: stack order, remaining frames (a
// negative one is unlimited), shield points and cooldown - on other addresses.
void test_round_trip()
{
    clear_registries();
    AttachEffectType &haste = effect_type("Haste", 100, 2, -1, 1.0, 0.5);
    AttachEffectType &power = effect_type("Power", -1, 1, -1, 2.0);
    ShieldType &test = shield_type("Test", 100, 1.0, 2);

    Tables source;
    Objects objects;
    void *first = objects.add((void *)0x10, 41);
    void *second = objects.add((void *)0x20, 42);
    source.effects.find_or_make(first).attach(&haste, 7);
    source.effects.find_or_make(first).attach(&haste, 3);
    source.effects.find_or_make(first).attach(&power);
    Shield &shield = source.shields.find_or_make(second);
    shield.type = &test;
    shield.current = 40;
    shield.cooldown = 1;

    SavedState state;
    CHECK(snapshot(source.view(), objects.save_context(), state) == SaveError::none);
    CHECK(state.objects.size() == 2);
    CHECK(state.objects[0].id == 41 && state.objects[1].id == 42);   // id order
    CHECK(state.objects[0].effects.size() == 3);
    CHECK(state.objects[0].effects[0].type == "Haste" && state.objects[0].effects[0].remaining == 7);
    CHECK(state.objects[0].effects[1].type == "Haste" && state.objects[0].effects[1].remaining == 3);
    CHECK(state.objects[0].effects[2].type == "Power" && state.objects[0].effects[2].remaining == -1);
    CHECK(state.objects[0].shield.present == false);
    CHECK(state.objects[1].effects.empty());
    CHECK(state.objects[1].shield.present && state.objects[1].shield.current == 40);
    state.houses.push_back(SavedState::HouseStolenTech{7, 0x80000001u, 0x00000004u});
    state.factories.push_back(SavedState::FactoryOwner{55, 2});

    // One object holding both an AttachEffect and a shield is one record, not a
    // duplicate id (the two tables are merged by object).
    source.shields.find_or_make(first).type = &test;
    source.shields.find_or_make(first).current = 10;
    SavedState both;
    CHECK(snapshot(source.view(), objects.save_context(), both) == SaveError::none);
    CHECK(both.objects.size() == 2);
    CHECK(both.objects[0].shield.present && !both.objects[0].effects.empty());

    std::vector<std::uint8_t> bytes;
    CHECK(encode(state, bytes) == SaveError::none);
    CHECK(bytes.size() > kSaveHeaderSize);

    SavedState decoded;
    CHECK(decode(bytes, decoded) == SaveError::none);
    CHECK(decoded.objects.size() == 2);
    CHECK(decoded.objects[0].effects.size() == 3);
    CHECK(decoded.objects[0].effects[1].remaining == 3);
    CHECK(decoded.houses.size() == 1);
    CHECK(decoded.houses[0].id == 7 && decoded.houses[0].mask == 0x80000001u);
    CHECK(decoded.houses[0].factory_plans == 0x00000004u);
    CHECK(decoded.factories.size() == 1 && decoded.factories[0].id == 55 && decoded.factories[0].initial_owner == 2);

    Tables target;
    Objects loaded;
    void *first_again = loaded.add((void *)0x1000, 41);   // same ids, new addresses
    void *second_again = loaded.add((void *)0x2000, 42);
    LoadResult result = load(bytes, target.view(), loaded.load_context());
    CHECK(result.error == SaveError::none);
    CHECK(result.objects == 2);
    CHECK(result.effects == 3);

    AttachEffectList *list = target.effects.find(first_again);
    CHECK(list && list->count() == 3);
    CHECK(list->at(0).type == &haste && list->at(0).remaining == 7);
    CHECK(list->at(1).type == &haste && list->at(1).remaining == 3);
    CHECK(list->at(2).type == &power && list->at(2).remaining == -1);
    Shield *restored = target.shields.find(second_again);
    CHECK(restored && restored->type == &test && restored->current == 40 && restored->cooldown == 1);
    CHECK(target.effects.find(second_again) == nullptr);
    CHECK(target.shields.find(first_again) == nullptr);
}

// The stream is deterministic: the tables' hash layout (insertion order) does
// not change one byte.
void test_deterministic()
{
    clear_registries();
    AttachEffectType &buff = effect_type("Buff", 10, 3);
    Objects objects;
    void *a = objects.add((void *)0x30, 1);
    void *b = objects.add((void *)0x40, 2);
    void *c = objects.add((void *)0x50, 3);

    Tables one;
    one.effects.find_or_make(a).attach(&buff, 5);
    one.effects.find_or_make(b).attach(&buff, 6);
    one.effects.find_or_make(c).attach(&buff, 7);
    Tables other;
    other.effects.find_or_make(c).attach(&buff, 7);
    other.effects.find_or_make(a).attach(&buff, 5);
    other.effects.find_or_make(b).attach(&buff, 6);

    SavedState first, second;
    CHECK(snapshot(one.view(), objects.save_context(), first) == SaveError::none);
    CHECK(snapshot(other.view(), objects.save_context(), second) == SaveError::none);
    std::vector<std::uint8_t> first_bytes, second_bytes;
    CHECK(encode(first, first_bytes) == SaveError::none);
    CHECK(encode(second, second_bytes) == SaveError::none);
    CHECK(first_bytes == second_bytes);
}

// Nothing to save is a valid, tiny stream that loads into nothing.
void test_empty()
{
    clear_registries();
    Tables tables;
    Objects objects;
    SavedState state;
    CHECK(snapshot(tables.view(), objects.save_context(), state) == SaveError::none);
    CHECK(state.objects.empty());
    std::vector<std::uint8_t> bytes;
    CHECK(encode(state, bytes) == SaveError::none);
    CHECK(bytes.size() == kSaveHeaderSize + 12);  // object, house-state and factory-origin counts

    LoadResult result = load(bytes, tables.view(), objects.load_context());
    CHECK(result.error == SaveError::none);
    CHECK(result.objects == 0 && result.effects == 0);
    CHECK(tables.effects.empty() && tables.shields.empty());
}

// Container v2 contained the same house stolen-tech records but no factory
// plans or factory-origin table. Keep old extension saves readable.
void test_previous_container_version()
{
    detail::SaveWriter payload;
    payload.u32(0); // objects
    payload.u32(1); // houses
    payload.u64(17);
    payload.u32(0x20u);
    detail::SaveWriter header;
    header.u32(kSaveMagic);
    header.u16(kSaveContainerPreviousVersion);
    header.u16(kAttachEffectShieldProfile.id);
    header.u16(kAttachEffectShieldProfile.revision);
    header.u16(0);
    header.u32((std::uint32_t)payload.bytes().size());
    std::uint32_t checksum = crc32(header.bytes().data(), header.bytes().size());
    checksum = crc32(payload.bytes().data(), payload.bytes().size(), checksum);
    header.u32(checksum);
    std::vector<std::uint8_t> bytes = header.bytes();
    bytes.insert(bytes.end(), payload.bytes().begin(), payload.bytes().end());

    SavedState decoded;
    CHECK(decode(bytes, decoded) == SaveError::none);
    CHECK(decoded.houses.size() == 1 && decoded.houses[0].id == 17);
    CHECK(decoded.houses[0].mask == 0x20u && decoded.houses[0].factory_plans == 0);
    CHECK(decoded.factories.empty());
}

// A type the rules no longer define is not guessed at: the load fails and the
// tables keep what they had.
void test_unknown_types()
{
    clear_registries();
    effect_type("Known", 10);
    shield_type("KnownShield", 10);
    Objects objects;
    void *object = objects.add((void *)0x60, 7);
    Tables tables;
    tables.effects.find_or_make(object).attach(registries().attach_effects.find("Known"), 4);

    SavedState bad_effect;
    SavedObject record;
    record.id = 7;
    record.effects.push_back(SavedEffect{"Gone", 3});
    bad_effect.objects.push_back(record);
    std::vector<std::uint8_t> bytes;
    CHECK(encode(bad_effect, bytes) == SaveError::none);
    LoadResult result = load(bytes, tables.view(), objects.load_context());
    CHECK(result.error == SaveError::unknown_effect);
    CHECK(tables.effects.find(object) && tables.effects.find(object)->count() == 1);
    CHECK(tables.effects.find(object)->at(0).remaining == 4);

    SavedState bad_shield;
    record = SavedObject{};
    record.id = 7;
    record.shield.present = true;
    record.shield.type = "GoneShield";
    bad_shield.objects.push_back(record);
    CHECK(encode(bad_shield, bytes) == SaveError::none);
    result = load(bytes, tables.view(), objects.load_context());
    CHECK(result.error == SaveError::unknown_shield);
    CHECK(tables.shields.find(object) == nullptr);
}

// Every kind of damage to the stream is named, and never applied.
void test_bad_streams()
{
    clear_registries();
    effect_type("Buff", 10);
    Objects objects;
    void *object = objects.add((void *)0x70, 9);
    Tables tables;
    SavedState state;
    SavedObject record;
    record.id = 9;
    record.effects.push_back(SavedEffect{"Buff", 5});
    state.objects.push_back(record);
    std::vector<std::uint8_t> bytes;
    CHECK(encode(state, bytes) == SaveError::none);

    SavedState decoded;
    CHECK(decode(std::vector<std::uint8_t>{}, decoded) == SaveError::truncated);
    CHECK(decode(std::vector<std::uint8_t>(bytes.begin(), bytes.begin() + kSaveHeaderSize - 1), decoded) == SaveError::truncated);
    CHECK(decode(std::vector<std::uint8_t>(bytes.begin(), bytes.end() - 1), decoded) == SaveError::truncated);
    CHECK(decoded.objects.empty());   // nothing assigned on failure

    std::vector<std::uint8_t> damaged = bytes;
    damaged[0] ^= 0xFF;
    CHECK(decode(damaged, decoded) == SaveError::bad_magic);
    damaged = bytes;
    damaged[4] = 4;
    CHECK(decode(damaged, decoded) == SaveError::container_version);
    damaged = bytes;
    damaged[6] = 9;
    CHECK(decode(damaged, decoded) == SaveError::profile);
    damaged = bytes;
    damaged[8] = 9;
    CHECK(decode(damaged, decoded) == SaveError::profile_revision);
    damaged = bytes;
    damaged[10] = 1;
    CHECK(decode(damaged, decoded) == SaveError::bad_flags);
    damaged = bytes;
    damaged[12] = damaged[13] = damaged[14] = damaged[15] = 0xFF;
    CHECK(decode(damaged, decoded) == SaveError::stream_limit);
    damaged = bytes;
    damaged.back() ^= 0xFF;
    CHECK(decode(damaged, decoded) == SaveError::checksum);
    damaged = bytes;
    damaged.push_back(0);
    CHECK(decode(damaged, decoded) == SaveError::trailing_data);

    // A load from a damaged stream changes nothing.
    LoadResult result = load(damaged, tables.view(), objects.load_context());
    CHECK(result.error == SaveError::trailing_data);
    CHECK(tables.effects.find(object) == nullptr);
}

// A repeated id cannot name two objects.
void test_duplicate_ids()
{
    clear_registries();
    effect_type("Buff", 10);
    SavedState state;
    SavedObject record;
    record.id = 5;
    record.effects.push_back(SavedEffect{"Buff", 1});
    state.objects.push_back(record);
    state.objects.push_back(record);
    std::vector<std::uint8_t> bytes;
    CHECK(encode(state, bytes) == SaveError::none);   // a serializer, not a validator
    SavedState decoded;
    CHECK(decode(bytes, decoded) == SaveError::duplicate_id);

    // Two ids that resolve to one live object are the same hazard.
    Objects objects;
    void *object = objects.add((void *)0x80, 1);
    objects.by_id[2] = object;
    Tables tables;
    SavedState two;
    record = SavedObject{};
    record.id = 1;
    two.objects.push_back(record);
    record.id = 2;
    two.objects.push_back(record);
    CHECK(encode(two, bytes) == SaveError::none);
    CHECK(decode(bytes, decoded) == SaveError::none);
    LoadResult result = apply(decoded, tables.view(), objects.load_context());
    CHECK(result.error == SaveError::duplicate_id);
    CHECK(tables.effects.empty() && tables.shields.empty());

    // Snapshot refuses two objects that claim one id.
    Objects shared;
    void *a = shared.add((void *)0x90, 4);
    shared.ids[(void *)0x91] = 4;
    Tables source;
    source.effects.find_or_make(a).attach(registries().attach_effects.find("Buff"), 1);
    source.effects.find_or_make((void *)0x91).attach(registries().attach_effects.find("Buff"), 1);
    SaveContext context = shared.save_context();
    context.id_of = [&shared](void *o) { return shared.ids.at(o); };
    SavedState out;
    CHECK(snapshot(source.view(), context, out) == SaveError::duplicate_id);
}

// A declared count or length is checked against the limits before it is used.
void test_huge_counts()
{
    clear_registries();
    effect_type("Buff", 10);
    SavedState decoded;

    Payload objects;
    objects.u32(0xFFFFFFFFu);
    CHECK(decode(make_stream(objects.bytes), decoded) == SaveError::object_limit);

    Payload effects;
    effects.u32(1);
    plain_object(effects, 1);
    // Rewrite the record with an effect count over the limit.
    Payload many;
    many.u32(1).u64(1).name("").u16(0xFFFF);
    CHECK(decode(make_stream(many.bytes), decoded) == SaveError::effect_limit);

    Payload long_name;
    long_name.u32(1).u64(1).name("").u16(1).u16(0xFFFF);
    CHECK(decode(make_stream(long_name.bytes), decoded) == SaveError::name_limit);

    Payload bad_shield_flag;
    bad_shield_flag.u32(1).u64(1).name("").u16(0).u8(2);
    CHECK(decode(make_stream(bad_shield_flag.bytes), decoded) == SaveError::bad_value);
}

// A failed load of any kind leaves the tables exactly as they were.
void test_failed_load_keeps_state()
{
    clear_registries();
    AttachEffectType &buff = effect_type("Buff", 10);
    ShieldType &shield = shield_type("Guard", 50, 1.0, 3);
    Objects objects;
    void *object = objects.add((void *)0xA0, 11);
    Tables tables;
    tables.effects.find_or_make(object).attach(&buff, 6);
    Shield &live = tables.shields.find_or_make(object);
    live.type = &shield;
    live.current = 20;
    live.cooldown = 2;

    auto unchanged = [&]() {
        AttachEffectList *list = tables.effects.find(object);
        Shield *at = tables.shields.find(object);
        return list && list->count() == 1 && list->at(0).type == &buff && list->at(0).remaining == 6 &&
               at && at->type == &shield && at->current == 20 && at->cooldown == 2;
    };

    // Unknown effect, then unknown shield, then a missing object.
    SavedState state;
    SavedObject record;
    record.id = 11;
    record.effects.push_back(SavedEffect{"Missing", 1});
    state.objects.push_back(record);
    std::vector<std::uint8_t> bytes;
    CHECK(encode(state, bytes) == SaveError::none);
    CHECK(load(bytes, tables.view(), objects.load_context()).error == SaveError::unknown_effect);
    CHECK(unchanged());

    state.objects[0].effects.clear();
    state.objects[0].shield.present = true;
    state.objects[0].shield.type = "Missing";
    CHECK(encode(state, bytes) == SaveError::none);
    CHECK(load(bytes, tables.view(), objects.load_context()).error == SaveError::unknown_shield);
    CHECK(unchanged());

    state.objects[0].shield.present = false;
    CHECK(encode(state, bytes) == SaveError::none);
    Objects other;
    CHECK(load(bytes, tables.view(), other.load_context()).error == SaveError::object_not_found);
    CHECK(unchanged());

    // A stream from a later revision is rejected whole.
    CHECK(load(bytes, tables.view(), objects.load_context(), SaveLimits{}, SaveProfile{1, 2}).error ==
          SaveError::profile_revision);
    CHECK(unchanged());
}

// A changed type cap makes a saved stack impossible to rebuild: the load says
// so instead of silently restoring a different stack.
void test_rules_change_not_restorable()
{
    clear_registries();
    AttachEffectType &stack = effect_type("Stack", 10, 2);
    Objects objects;
    void *object = objects.add((void *)0xB0, 12);
    Tables source;
    source.effects.find_or_make(object).attach(&stack, 4);
    source.effects.find_or_make(object).attach(&stack, 8);
    SavedState state;
    CHECK(snapshot(source.view(), objects.save_context(), state) == SaveError::none);
    std::vector<std::uint8_t> bytes;
    CHECK(encode(state, bytes) == SaveError::none);

    stack.max_stack = 1;   // the rules changed since the save
    Tables target;
    LoadResult result = load(bytes, target.view(), objects.load_context());
    CHECK(result.error == SaveError::effects_not_restorable);
    CHECK(target.effects.find(object) == nullptr);
}

// The recorded TechnoType name is checked against the live object's when the
// caller offers it, case-insensitively; without it the load does not guess.
void test_owner_type()
{
    clear_registries();
    effect_type("Buff", 10);
    Objects objects;
    void *object = objects.add((void *)0xC0, 13, "MTNK");
    Tables source;
    source.effects.find_or_make(object).attach(registries().attach_effects.find("Buff"), 2);
    int type_key = 0;
    source.types[object] = &type_key;
    SaveContext save = objects.save_context();
    save.type_name_of = [](void *) { return std::string("MTNK"); };
    SavedState state;
    CHECK(snapshot(source.view(), save, state) == SaveError::none);
    CHECK(state.objects.size() == 1 && state.objects[0].owner_type == "MTNK");
    std::vector<std::uint8_t> bytes;
    CHECK(encode(state, bytes) == SaveError::none);

    Tables target;
    LoadResult result = load(bytes, target.view(), objects.load_context());
    CHECK(result.error == SaveError::none);   // no live name offered: no check

    Objects renamed;
    void *other = renamed.add((void *)0xD0, 13, "HTNK");
    Tables refused;
    result = load(bytes, refused.view(), renamed.load_context());
    CHECK(result.error == SaveError::owner_mismatch);
    CHECK(refused.effects.find(other) == nullptr);

    Objects same;
    same.add((void *)0xE0, 13, "mtnk");
    result = load(bytes, target.view(), same.load_context());
    CHECK(result.error == SaveError::none);
}

// A name at the limit is fine; one past it is refused by the writer (a 16-bit
// length would truncate) and by the reader.
void test_name_limit()
{
    clear_registries();
    std::string longest(SaveLimits{}.max_name, 'A');
    effect_type(longest.c_str(), 10);
    Objects objects;
    void *object = objects.add((void *)0xF0, 14);
    Tables source;
    source.effects.find_or_make(object).attach(registries().attach_effects.find(longest), 1);
    SavedState state;
    CHECK(snapshot(source.view(), objects.save_context(), state) == SaveError::none);
    std::vector<std::uint8_t> bytes;
    CHECK(encode(state, bytes) == SaveError::none);
    Tables target;
    CHECK(load(bytes, target.view(), objects.load_context()).error == SaveError::none);

    SavedState too_long = state;
    too_long.objects[0].effects[0].type.push_back('A');
    CHECK(encode(too_long, bytes) == SaveError::name_limit);
    CHECK(bytes.empty());
}

// Values the model cannot hold are refused at both ends.
void test_bad_values()
{
    clear_registries();
    effect_type("Buff", 10);
    shield_type("Guard", 10);
    SavedState state;
    SavedObject record;
    record.id = 1;
    record.effects.push_back(SavedEffect{"", 1});
    state.objects.push_back(record);
    std::vector<std::uint8_t> bytes;
    CHECK(encode(state, bytes) == SaveError::bad_value);

    state.objects[0].effects[0].type = "Buff";
    state.objects[0].shield.present = true;
    state.objects[0].shield.type = "Guard";
    state.objects[0].shield.current = -1;
    CHECK(encode(state, bytes) == SaveError::bad_value);
}

}  // namespace

int main()
{
    test_round_trip();
    test_deterministic();
    test_empty();
    test_previous_container_version();
    test_unknown_types();
    test_bad_streams();
    test_duplicate_ids();
    test_huge_counts();
    test_failed_load_keeps_state();
    test_rules_change_not_restorable();
    test_owner_type();
    test_name_limit();
    test_bad_values();
    if (failures) {
        std::fprintf(stderr, "ext save: %d check(s) failed\n", failures);
        return 1;
    }
    std::printf("ext save: all checks passed\n");
    return 0;
}
