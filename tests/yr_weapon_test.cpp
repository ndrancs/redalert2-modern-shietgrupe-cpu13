// SPDX-License-Identifier: GPL-3.0-or-later
// Host regression test for yr/glue/yr_weapon.hpp (the weapon extensions' pure
// model): burst delays and the ExtraWarheads picker. CI compiles it with g++.
#include "../yr/glue/yr_weapon.hpp"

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

void test_burst_delays()
{
    std::vector<int> none;
    CHECK(burst_delay(none, 0) == 0);      // the first shot is immediate
    CHECK(burst_delay(none, 1) == -1);     // later shots: the engine's own logic
    std::vector<int> list{10, 20};
    CHECK(burst_delay(list, 0) == 0);
    CHECK(burst_delay(list, 1) == 10);
    CHECK(burst_delay(list, 2) == 20);
    CHECK(burst_delay(list, 9) == 20);     // the last value repeats
    std::vector<int> old_logic{10, -1};
    CHECK(burst_delay(old_logic, 2) == -1);   // -1 keeps the engine's logic for that shot
}

void test_at_or_last()
{
    std::vector<int> list{5, 7};
    CHECK(at_or_last(list, 0, 1) == 5);
    CHECK(at_or_last(list, 1, 1) == 7);
    CHECK(at_or_last(list, 5, 1) == 7);    // past the end: the last
    CHECK(at_or_last(list, -1, 1) == 7);
    CHECK(at_or_last(std::vector<int>{}, 3, 9) == 9);
}

void test_extra_warheads()
{
    WeaponExtData data;
    ExtraWarhead none = pick_extra_warhead(data, 100, {});
    CHECK(none.index == -1 && none.damage == 0);

    // Without weights: each listed warhead is tried in order against its chance.
    data.extra_warheads = {"A", "B"};
    data.extra_chances = {0.5, 1.0};
    data.extra_damage = {50};
    data.extra_full = {false};
    ExtraWarhead first = pick_extra_warhead(data, 100, {0.2, 0.9});
    CHECK(first.index == 0 && first.damage == 50 && !first.full);
    // 0.7 > A's 0.5: B is tried; its chance is the last listed (1.0) and its
    // damage and full flag are the last listed too (one damage, one flag).
    ExtraWarhead second = pick_extra_warhead(data, 100, {0.7, 0.9});
    CHECK(second.index == 1 && second.damage == 50 && !second.full);
    // Past a list, the fallback is used only when nothing is listed at all.
    WeaponExtData no_full = data;
    no_full.extra_full.clear();
    CHECK(pick_extra_warhead(no_full, 100, {0.7, 0.9}).full);
    // A miss everywhere: nothing.
    data.extra_chances = {0.1};
    CHECK(pick_extra_warhead(data, 100, {0.5, 0.5}).index == -1);

    // With weights: the roll's chance gates, the same dice picks the entry, then
    // the detonation chance is drawn.
    WeaponExtData weighted;
    weighted.extra_warheads = {"A", "B", "C"};
    weighted.extra_weights = {{1, 3}};   // 25% A, 75% B
    weighted.extra_rolls = {1.0};
    weighted.extra_chances = {1.0};
    CHECK(pick_extra_warhead(weighted, 10, {0.1, 0.5}).index == 0);
    CHECK(pick_extra_warhead(weighted, 10, {0.5, 0.5}).index == 1);
    weighted.extra_rolls = {0.4};
    CHECK(pick_extra_warhead(weighted, 10, {0.5, 0.5}).index == -1);   // 0.5 > roll chance 0.4
}

}  // namespace

int main()
{
    test_burst_delays();
    test_at_or_last();
    test_extra_warheads();
    if (failures) {
        std::fprintf(stderr, "weapon ext: %d check(s) failed\n", failures);
        return 1;
    }
    std::printf("weapon ext: all checks passed\n");
    return 0;
}
