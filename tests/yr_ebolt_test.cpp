// SPDX-License-Identifier: GPL-3.0-or-later
// Host regression test for yr/glue/yr_ebolt.hpp (the EBolt extension's pure
// model): per-strand colours, disabled strands and the arc bound. CI compiles
// it with g++.
#include "../yr/glue/yr_ebolt.hpp"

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

struct TestIni : IniSource {
    std::map<std::string, std::string> values;
    std::string read(std::string const &section, std::string const &key) const override
    {
        auto found = values.find(section + "." + key);
        return found == values.end() ? std::string() : found->second;
    }
    std::vector<std::string> entries(std::string const &) const override { return {}; }
};

void test_load()
{
    TestIni ini;
    ini.values["EW.Bolt.Color1"] = "255,0,0";
    ini.values["EW.Bolt.Disable2"] = "yes";
    ini.values["EW.Bolt.Arcs"] = "3";
    EBoltExtData data;
    load_ebolt_ext(ini, "EW", data);
    int red = 0, green = 0, blue = 0;
    CHECK(ebolt_color(data, 0, &red, &green, &blue));
    CHECK(red == 255 && green == 0 && blue == 0);
    CHECK(!ebolt_color(data, 1, &red, &green, &blue));   // not named: the engine's colour
    CHECK(ebolt_drawn(data, 0));
    CHECK(!ebolt_drawn(data, 1));                        // disabled
    CHECK(ebolt_drawn(data, 2));
    CHECK(data.arcs == 3);

    // The defaults: every strand drawn, the engine's colours, eight arcs.
    EBoltExtData plain;
    load_ebolt_ext(ini, "MISSING", plain);
    CHECK(plain.arcs == kEboltMaxArcs);
    for (int i = 0; i < kEboltStrands; ++i) CHECK(ebolt_drawn(plain, i) && !plain.has_color[i]);

    // Out-of-range strands are never drawn and never coloured.
    CHECK(!ebolt_drawn(data, -1) && !ebolt_drawn(data, 3));
    CHECK(!ebolt_color(data, 7, &red, &green, &blue));
}

void test_arc_bound()
{
    TestIni ini;
    // The engine's segment stack holds eight: a larger Bolt.Arcs is clamped
    // instead of overflowing it (an upstream bug not reproduced).
    ini.values["EW.Bolt.Arcs"] = "99";
    EBoltExtData data;
    load_ebolt_ext(ini, "EW", data);
    CHECK(data.arcs == kEboltMaxArcs);
    ini.values["EW.Bolt.Arcs"] = "-4";
    load_ebolt_ext(ini, "EW", data);
    CHECK(data.arcs == 0);
    ini.values["EW.Bolt.Arcs"] = "not a number";
    load_ebolt_ext(ini, "EW", data);
    CHECK(data.arcs == kEboltMaxArcs);
}

// Bolt.Duration is the engine's Lifetime exponent: 2^(clamp(n,1,31)-1).
void test_duration_and_lifetime()
{
    CHECK(ebolt_lifetime(1) == 1);
    CHECK(ebolt_lifetime(17) == (1 << 16));
    CHECK(ebolt_lifetime(0) == 1);          // clamped up to 1
    CHECK(ebolt_lifetime(32) == (1 << 30)); // clamped down to 31
    CHECK(ebolt_lifetime(-5) == 1);

    TestIni ini;
    ini.values["EW.Bolt.Duration"] = "5";
    ini.values["EW.Bolt.FollowFLH"] = "yes";
    ini.values["EW.Bolt.ParticleSystem"] = "SparkSys";
    EBoltExtData data;
    load_ebolt_ext(ini, "EW", data);
    CHECK(data.duration == 5);
    CHECK(data.has_follow_flh && data.follow_flh);
    CHECK(data.particle_system == "SparkSys");

    // Absent keys: the default duration, no FLH override, no particle system.
    TestIni empty;
    load_ebolt_ext(empty, "EW", data);
    CHECK(data.duration == kEboltDefaultDuration);
    CHECK(!data.has_follow_flh && !data.follow_flh);
    CHECK(data.particle_system.empty());
}

}  // namespace

int main()
{
    test_load();
    test_arc_bound();
    test_duration_and_lifetime();
    if (failures) {
        std::fprintf(stderr, "ebolt ext: %d check(s) failed\n", failures);
        return 1;
    }
    std::printf("ebolt ext: all checks passed\n");
    return 0;
}
