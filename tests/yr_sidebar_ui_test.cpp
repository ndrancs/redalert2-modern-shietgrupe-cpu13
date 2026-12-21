// SPDX-License-Identifier: GPL-3.0-or-later
// Host regression test for yr/glue/yr_sidebar_ui.hpp (sidebar counters,
// producing progress, superweapon sidebar layout).
// CI compiles it with g++.
#include "../yr/glue/yr_sidebar_ui.hpp"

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

bool same_color(UiColor a, UiColor b)
{
    return a.r == b.r && a.g == b.g && a.b == b.b;
}

}  // namespace

int main()
{
    const UiColor green{0, 255, 0}, yellow{255, 255, 0}, red{255, 0, 0}, grey{128, 128, 128};

    // Counter text: both numbers, only the maximum, or only the active one.
    CHECK(harvester_counter_text(3, 5, L"H", false, false) == L"H3/5");
    CHECK(harvester_counter_text(3, 5, L"H", false, true) == L"H5");
    CHECK(harvester_counter_text(3, 5, L"H", true, true) == L"H3");
    CHECK(harvester_counter_text(0, 0, L"", false, false) == L"0/0");

    // Harvester colour: strict thresholds; no harvesters is a full ratio.
    CHECK(same_color(harvester_counter_color(5, 5, green, yellow, red), green));
    CHECK(same_color(harvester_counter_color(0, 0, green, yellow, red), green));
    CHECK(same_color(harvester_counter_color(9, 10, green, yellow, red), yellow));  // 0.9 > 0.5, not > 0.99
    CHECK(same_color(harvester_counter_color(5, 10, green, yellow, red), red));    // 0.5 is not > 0.5
    CHECK(same_color(harvester_counter_color(4, 10, green, yellow, red), red));
    CHECK(same_color(harvester_counter_color(99, 100, green, yellow, red, 0.5, 0.2), green));

    // Power delta text and colour.
    CHECK(power_delta_text(100, 20, L"P", L"BLACK", false) == L"P+80");
    CHECK(power_delta_text(100, 120, L"P", L"BLACK", false) == L"P-20");
    CHECK(power_delta_text(100, 120, L"P", L"BLACK", true) == L"BLACK");
    CHECK(same_color(power_delta_color(100, 50, green, yellow, red, grey, false), green));
    CHECK(same_color(power_delta_color(100, 75, green, yellow, red, grey, false), yellow));  // exactly 0.75
    CHECK(same_color(power_delta_color(100, 100, green, yellow, red, grey, false), yellow)); // exactly 1.0
    CHECK(same_color(power_delta_color(100, 120, green, yellow, red, grey, false), red));
    CHECK(same_color(power_delta_color(0, 5, green, yellow, red, grey, false), red));
    CHECK(same_color(power_delta_color(0, 0, green, yellow, red, grey, false), yellow));
    CHECK(same_color(power_delta_color(100, 120, green, yellow, red, grey, true), grey));

    // Weeds text truncates like the game's int cast.
    CHECK(weeds_counter_text(12.9) == L"12");

    // Counter positions: middle of the sidebar plus the base and offset.
    CHECK(sidebar_counter_position(200, SIDEBAR_HARVESTER_BASE_X, UiPoint{3, 4}).x == 100 + 50 + 3);
    CHECK(sidebar_counter_position(200, SIDEBAR_POWER_BASE_X, UiPoint{0, 0}).x == 30);
    CHECK(sidebar_counter_position(200, 0, UiPoint{0, 7}).y == 9);

    // Producing progress: 54 steps over the shape's frames, clamped.
    CHECK(producing_progress_frame(0, 10) == 0);
    CHECK(producing_progress_frame(54, 10) == 9);
    CHECK(producing_progress_frame(27, 10) == 4);
    CHECK(producing_progress_frame(27, 1) == -1);
    CHECK(producing_progress_frame(-1, 10) == -1);
    CHECK(producing_progress_frame(100, 10) == 9);

    // Credits step clamp: a non-positive maximum keeps the current step.
    CHECK(credits_step_clamp(200, 143) == 143);
    CHECK(credits_step_clamp(100, 143) == 100);
    CHECK(credits_step_clamp(200, 0) == 200);

    // Centred pause background.
    CHECK(center_pause_menu_background(100, 50, 800, 600).x == (800 - 168 - 100) / 2);
    CHECK(center_pause_menu_background(100, 50, 800, 600).y == (600 - 32 - 50) / 2);

    // Superweapon sidebar capacity: a pyramid loses one per later column.
    CHECK(sw_column_capacity(5, 0, true) == 5);
    CHECK(sw_column_capacity(5, 2, true) == 3);
    CHECK(sw_column_capacity(5, 5, true) == 0);
    CHECK(sw_column_capacity(5, 2, false) == 5);
    CHECK(sw_max_buttons(5, 3, true) == 12);
    CHECK(sw_max_buttons(5, 3, false) == 15);
    CHECK(sw_max_buttons(0, 3, true) == 0);

    // Priority houses sort first; a tie leaves the game's order.
    CHECK(sw_priority_compare(1, 0, 1) == 1);
    CHECK(sw_priority_compare(1, 1, 0) == -1);
    CHECK(sw_priority_compare(1, 0, 0) == 0);
    CHECK(sw_priority_compare(1, 1, 1) == 0);

    if (failures) {
        std::fprintf(stderr, "sidebar-ui: %d check(s) failed\n", failures);
        return 1;
    }
    std::printf("sidebar-ui: all checks passed\n");
    return 0;
}
