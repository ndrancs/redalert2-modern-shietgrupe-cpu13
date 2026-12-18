// SPDX-License-Identifier: GPL-3.0-or-later
// Host regression test for yr/glue/yr_tooltip_text.hpp (extended cameo
// tooltips, timer labels and tooltip placement).
// CI compiles it with g++.
#include "../yr/glue/yr_tooltip_text.hpp"

#include <cstdio>
#include <string>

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
    // Ticks to seconds: the plain 15 a second, adaptive by frame rate, by game
    // speed, and CustomGS. A zero denominator is treated as one.
    CHECK(tick_time_to_seconds(30, false, false, 60, 2) == 2);
    CHECK(tick_time_to_seconds(120, true, true, 60, 2) == 2);
    CHECK(tick_time_to_seconds(120, true, false, 60, 2) == 4);   // 60/2 = 30
    CHECK(tick_time_to_seconds(120, true, false, 60, 0) == 2);   // game speed 0: fps
    CHECK(tick_time_to_seconds(120, true, false, 60, 2, true) == 2);
    CHECK(tick_time_to_seconds(120, true, false, 0, 2) == 4);    // fps is not used without adaptive
    CHECK(tick_time_to_seconds(30, true, true, 0, 2) == 30);

    // mm:ss padding.
    CHECK(format_mm_ss(0) == L"00:00");
    CHECK(format_mm_ss(65) == L"01:05");
    CHECK(format_mm_ss(600) == L"10:00");
    CHECK(format_mm_ss(-5) == L"00:00");

    // A techno tooltip: name, cost and time, power, description.
    CHECK(techno_tooltip(L"Tank", 700, 65, 0, L"", L"$", L"T", L"P") == L"Tank\n$700 T01:05");
    CHECK(techno_tooltip(L"Tank", -700, 65, 20, L"Fast", L"$", L"T", L"P") == L"Tank\n+$700 T01:05 P+20\nFast");
    CHECK(techno_tooltip(L"Tank", 700, 65, -20, L"", L"$", L"T", L"P") == L"Tank\n$700 T01:05 P-20");

    // The shots format fills its two %d in order and keeps other text.
    CHECK(format_shots(L"Shots: %d", 2, 5) == L"Shots: 2");
    CHECK(format_shots(L"%d/%d left", 2, 5) == L"2/5 left");
    CHECK(format_shots(L"none", 2, 5) == L"none");

    // A superweapon tooltip: the first extra line has no leading space, later
    // ones do.
    CHECK(super_tooltip(L"Nuke", 0, 0, 0, 0, L"", L"", L"$", L"T") == L"Nuke");
    CHECK(super_tooltip(L"Nuke", 100, 65, 0, 0, L"", L"", L"$", L"T") == L"Nuke\n+$100 T01:05");
    CHECK(super_tooltip(L"Nuke", 100, 65, 2, 5, L"%d/%d", L"Desc", L"$", L"T") == L"Nuke\n+$100 T01:05 2/5\nDesc");
    CHECK(super_tooltip(L"Nuke", 0, 65, 2, 5, L"%d/%d", L"", L"$", L"T") == L"Nuke\nT01:05 2/5");

    // Tooltip Y stays in the view above the bottom bar: only a box taller
    // than the room moves up (the upstream rule), then never above the top.
    CHECK(clamp_tooltip_y(100, 20, 600) == 100);
    CHECK(clamp_tooltip_y(550, 100, 600) == 550);          // shorter than the room: unmoved
    CHECK(clamp_tooltip_y(550, 600, 600) == 518);          // moved up by 32
    CHECK(clamp_tooltip_y(-5, 100, 600) == 0);

    // Width and padding.
    CHECK(tooltip_max_width(300, 800) == 300);
    CHECK(tooltip_max_width(0, 800) == 800);
    CHECK(tooltip_padding(10, 300) == 5);
    CHECK(tooltip_padding(10, 0) == 10);

    // An anchored cameo tooltip sits left of the sidebar.
    CHECK(anchored_tooltip_x(800, 200) == 598);

    // The planning path shows in singleplayer, or for a controlled/allied house.
    CHECK(house_allied_with_current(true, true, false, false));
    CHECK(!house_allied_with_current(true, false, false, false));
    CHECK(house_allied_with_current(false, false, true, false));
    CHECK(house_allied_with_current(false, false, false, true));

    if (failures) {
        std::fprintf(stderr, "tooltip-text: %d check(s) failed\n", failures);
        return 1;
    }
    std::printf("tooltip-text: all checks passed\n");
    return 0;
}
