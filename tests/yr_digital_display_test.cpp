// SPDX-License-Identifier: GPL-3.0-or-later
// Host regression test for yr/glue/yr_digital_display.hpp (DigitalDisplayTypes
// text, colour, anchor and visibility).
// CI compiles it with g++.
#include "../yr/glue/yr_digital_display.hpp"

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
    const UiColor green{0, 255, 0}, yellow{255, 255, 0}, red{255, 0, 0};

    // Ratio: a zero maximum is full, never a division.
    CHECK(digital_ratio(50, 200) == 0.25);
    CHECK(digital_ratio(7, 0) == 1.0);

    // Text: timer, percentage, hidden maximum and the plain pair.
    CHECK(digital_text(0, 0, false, false, true) == L"0:00");
    CHECK(digital_text(65, 0, false, false, true) == L"1:05");
    CHECK(digital_text(90, 0, false, false, true) == L"1:30");
    CHECK(digital_text(3600, 0, false, false, true) == L"1:00:00");
    CHECK(digital_text(1, 3, true, false, false) == L"33%");
    CHECK(digital_text(7, 20, false, true, false) == L"7");
    CHECK(digital_text(7, 20, false, false, false) == L"7/20");

    // Colour: red first, then yellow, else green (Damageable::Get order).
    CHECK(same_color(digital_color(0.2, green, yellow, red, 0.5, 0.3), red));
    CHECK(same_color(digital_color(0.4, green, yellow, red, 0.5, 0.3), yellow));
    CHECK(same_color(digital_color(0.8, green, yellow, red, 0.5, 0.3), green));

    // Offsets: the type's, a shield delta, the shield default, a building's.
    CHECK(digital_apply_offsets(UiPoint{10, 10}, UiPoint{2, 3}, false, false, UiPoint{0, 0},
                                DIGITAL_INFO_HEALTH, false, DIGITAL_BUILDING_TOP).x == 12);
    CHECK(digital_apply_offsets(UiPoint{10, 10}, UiPoint{2, 3}, true, true, UiPoint{5, -5},
                                DIGITAL_INFO_HEALTH, false, DIGITAL_BUILDING_TOP).y == 8);
    CHECK(digital_apply_offsets(UiPoint{10, 10}, UiPoint{0, 0}, true, false, UiPoint{0, 0},
                                DIGITAL_INFO_SHIELD, false, DIGITAL_BUILDING_TOP).y == 0);
    CHECK(digital_apply_offsets(UiPoint{10, 10}, UiPoint{0, 0}, false, false, UiPoint{0, 0},
                                DIGITAL_INFO_HEALTH, true, DIGITAL_BUILDING_TOP).y == 6);
    CHECK(digital_apply_offsets(UiPoint{10, 10}, UiPoint{0, 0}, false, false, UiPoint{0, 0},
                                DIGITAL_INFO_HEALTH, true, DIGITAL_BUILDING_LEFT_TOP).x == 2);

    // The anchor's vertical shift sits above the extent and the shield pips.
    CHECK(digital_anchor_y(50, DIGITAL_ANCHOR_TOP, 12, false) == 38);
    CHECK(digital_anchor_y(50, DIGITAL_ANCHOR_TOP, 12, true) == 34);
    CHECK(digital_anchor_y(50, DIGITAL_ANCHOR_BOTTOM, 12, true) == 50);

    // Alignment shifts.
    CHECK(digital_align_x(100, 0x000, 20, 4, false) == 100);
    CHECK(digital_align_x(100, 0x100, 20, 4, false) == 98);
    CHECK(digital_align_x(100, 0x200, 20, 4, false) == 96);
    CHECK(digital_align_x(100, 0x200, 20, 4, true) == 80);

    // Shape frames: clamped ratio over the frame count.
    CHECK(digital_shape_frame(0.0, 10) == 0);
    CHECK(digital_shape_frame(1.0, 10) == 9);
    CHECK(digital_shape_frame(2.0, 10) == 9);
    CHECK(digital_shape_frame(-1.0, 10) == 0);
    CHECK(digital_shape_frame(0.5, 1) == 0);

    // Visibility: house, observer, special state, then the show flags.
    CHECK(digital_can_show(DIGITAL_SHOW_ALL, false, false, true, false, true, true, false));
    CHECK(!digital_can_show(DIGITAL_SHOW_ALL, false, false, true, true, false, true, false));
    CHECK(digital_can_show(DIGITAL_SHOW_ALL, false, false, true, false, true, true, true));
    CHECK(!digital_can_show(DIGITAL_SHOW_ALL, false, false, true, false, true, false, true));
    CHECK(digital_can_show(DIGITAL_SHOW_HOVER, true, false, true, false, true, true, false));
    CHECK(!digital_can_show(DIGITAL_SHOW_SELECTED, true, false, true, false, true, true, false));
    CHECK(digital_can_show(DIGITAL_SHOW_SELECT, false, true, true, false, true, true, false));
    CHECK(digital_can_show(DIGITAL_SHOW_IDLE, false, false, true, false, true, true, false));
    CHECK(!digital_can_show(DIGITAL_SHOW_IDLE, true, false, true, false, true, true, false));

    if (failures) {
        std::fprintf(stderr, "digital-display: %d check(s) failed\n", failures);
        return 1;
    }
    std::printf("digital-display: all checks passed\n");
    return 0;
}
