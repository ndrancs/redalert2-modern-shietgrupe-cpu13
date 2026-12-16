// SPDX-License-Identifier: GPL-3.0-or-later
// Host regression test for the extension layer's C bridge (ra2port/yr_ext_host.h
// and port/src/yr_ext_host.cpp), the way a YR unit reaches it: an INI of
// ordered key/value pairs and opaque engine pointers. CI compiles it with g++.
#include "ra2port/yr_ext_host.h"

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

// The engine's INI in a test: sections of ordered key/value pairs.
std::map<std::string, std::map<std::string, std::string>> sections;
std::map<std::string, std::vector<std::string>> order;

void put(std::string const &section, std::string const &key, std::string const &value)
{
    sections[section][key] = value;
    order[section].push_back(key);
}

char const *test_read(void *, char const *section, char const *key)
{
    static std::string value;
    value = sections[section][key];
    return value.c_str();
}

int test_entries(void *, char const *section, char const *(*emit)(void *, char const *), void *context)
{
    int count = 0;
    for (std::string const &key : order[section]) {
        emit(context, key.c_str());
        ++count;
    }
    return count;
}

char const *test_armor_name(int index)
{
    static char const *names[] = {"none", "flak", "plate", "light", "medium", "heavy",
                                  "wood", "steel", "concrete", "special_1", "special_2"};
    return index >= 0 && index < 11 ? names[index] : "";
}

}  // namespace

int main()
{
    put("ArmorTypes", "alpha", "wood");
    put("AttachEffectTypes", "Haste", "");
    put("Haste", "Duration", "3");
    put("Haste", "ArmorMultiplier", "0.5");
    put("MTNK", "AttachEffect.AttachTypes", "Haste");
    put("MTNK", "ShieldType", "none");

    // The rules load pass, then each techno type the units enumerate.
    yr_ext_load_rules(test_read, test_entries, test_armor_name, 11, nullptr);
    int type_key = 0;   // stands for a TechnoTypeClass pointer
    yr_ext_cache_type(&type_key, "MTNK");

    // Creation attaches the type's effect; damage is halved while it lasts.
    void *techno = (void *)1;
    yr_ext_techno_init(techno, &type_key, "MTNK");
    CHECK(yr_ext_techno_damage(techno, 100) == 50);
    CHECK(yr_ext_techno_damage(techno, 101) == 50);   // (int)(101 * 0.5) = 50

    // Three frames: it expires, and damage is whole again.
    for (int frame = 0; frame < 3; ++frame) yr_ext_techno_ai(techno, "MTNK");
    CHECK(yr_ext_techno_damage(techno, 100) == 100);

    // Another techno has nothing attached; a destroyed one is forgotten (a
    // reused address does not inherit the old effects).
    void *other = (void *)2;
    CHECK(yr_ext_techno_damage(other, 100) == 100);
    yr_ext_techno_init(techno, &type_key, "MTNK");
    CHECK(yr_ext_techno_damage(techno, 100) == 50);
    yr_ext_techno_destroy(techno);
    CHECK(yr_ext_techno_damage(techno, 100) == 100);

    // A type that attaches nothing, and an unknown type, are no-ops.
    int plain_key = 1;
    yr_ext_cache_type(&plain_key, "GAPOWR");
    void *plain = (void *)3;
    yr_ext_techno_init(plain, &plain_key, "GAPOWR");
    CHECK(yr_ext_techno_damage(plain, 100) == 100);
    yr_ext_techno_init(plain, (void const *)999, "UNKNOWN");
    CHECK(yr_ext_techno_damage(plain, 100) == 100);

    if (failures) {
        std::fprintf(stderr, "yr ext host: %d check(s) failed\n", failures);
        return 1;
    }
    std::printf("yr ext host: all checks passed\n");
    return 0;
}
