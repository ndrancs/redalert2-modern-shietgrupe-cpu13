// SPDX-License-Identifier: GPL-3.0-or-later
// Host regression test for yr/glue/yr_lasertrail.hpp (LaserTrail model).
// CI compiles it with g++.
#include "../yr/glue/yr_lasertrail.hpp"

#include <cstdio>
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

}  // namespace

int main()
{
    // The list split: commas, surrounding blanks and empty items.
    std::vector<std::string> names = split_trail_types(" Alpha , Beta,, Gamma\t");
    CHECK(names.size() == 3 && names[0] == "Alpha" && names[1] == "Beta" && names[2] == "Gamma");
    CHECK(split_trail_types("").empty());

    // Resolution against the registry: an unknown name keeps the others.
    Enumerable<LaserTrailType> registry;
    registry.find_or_create("Alpha");
    registry.find_or_create("Gamma");
    std::vector<int> types = resolve_trail_types(names, registry);
    CHECK(types.size() == 2 && types[0] == 0 && types[1] == 1);

    // The history ages, grows, and drops the points older than the fade
    // duration (the oldest first).
    LaserTrail trail;
    trail.type = 0;
    for (int i = 0; i < 5; ++i) trail_update(trail, i, 10 * i, 0, 2);
    CHECK(trail.points.size() == 3);
    CHECK(trail.points.front().x == 2);   // the oldest kept
    CHECK(trail.points.back().x == 4);    // the newest
    // A zero fade duration keeps only the newest point.
    trail_update(trail, 9, 9, 9, 0);
    CHECK(trail.points.size() == 1 && trail.points[0].x == 9);
    // A negative duration is treated as zero, never as "keep everything".
    trail_update(trail, 8, 8, 8, -5);
    CHECK(trail.points.size() == 1 && trail.points[0].x == 8);

    if (failures) {
        std::fprintf(stderr, "lasertrail: %d check(s) failed\n", failures);
        return 1;
    }
    std::printf("lasertrail: all checks passed\n");
    return 0;
}
