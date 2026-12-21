// SPDX-License-Identifier: GPL-3.0-or-later
// Sidebar UI model (Phobos batch B7c): the pure layout and text decisions of
// Phobos's sidebar counters, producing-progress bars and superweapon sidebar
// column (src/Misc/Hooks.UI.cpp, src/Ext/Sidebar/Hooks.cpp and
// src/Ext/Sidebar/SWSidebar/* in the pinned tree). Pure C++ (no game headers),
// host-tested by tests/yr_sidebar_ui_test.cpp; the engine seam draws the text
// and shapes at the positions these functions return.
#pragma once

#include <algorithm>
#include <string>

namespace yr_ext {

// A colour the way the game's ColorStruct and the INI's R,G,B hold it.
struct UiColor {
    int r = 0, g = 0, b = 0;
};

// A screen position in pixels.
struct UiPoint {
    int x = 0, y = 0;
};

// Sidebar.Counter.BaseX: the harvester/weeds counters sit right of the sidebar's
// middle, the power delta left of it (Phobos Hooks.UI.cpp).
enum {
    SIDEBAR_HARVESTER_BASE_X = 50,
    SIDEBAR_WEEDS_BASE_X = 50,
    SIDEBAR_POWER_BASE_X = -70,
    SIDEBAR_COUNTER_BASE_Y = 2
};

// The counter text: "label active/total", or only one number. HideMaxValue
// wins over OnlyMaxValue, as in Phobos.
inline std::wstring harvester_counter_text(int active, int total, std::wstring const &label,
                                          bool hide_max_value, bool only_max_value)
{
    std::wstring text = label;
    if (hide_max_value) {
        text += std::to_wstring(active);
    } else if (only_max_value) {
        text += std::to_wstring(total);
    } else {
        text += std::to_wstring(active);
        text += L"/";
        text += std::to_wstring(total);
    }
    return text;
}

// The harvester counter's colour: the active/total ratio above ConditionYellow
// is green, above ConditionRed yellow, else red. No harvesters is a full ratio.
inline UiColor harvester_counter_color(int active, int total, UiColor green, UiColor yellow, UiColor red,
                                       double condition_yellow = 0.99, double condition_red = 0.5)
{
    const double percentage = total == 0 ? 1.0 : static_cast<double>(active) / static_cast<double>(total);
    if (percentage > condition_yellow) return green;
    if (percentage > condition_red) return yellow;
    return red;
}

// The power delta text: "+delta" or "-delta" after the label, or the blackout
// label while a blackout is in progress.
inline std::wstring power_delta_text(int output, int drain, std::wstring const &label,
                                    std::wstring const &blackout_label, bool blackout)
{
    if (blackout) return blackout_label;
    const int delta = output - drain;
    std::wstring text = label;
    text += delta < 0 ? L"-" : L"+";
    text += std::to_wstring(delta < 0 ? -static_cast<long long>(delta) : delta);
    return text;
}

// The power delta's colour: drain/output below ConditionYellow is green, at or
// below ConditionRed yellow, else red; a blackout is grey. A house with no
// output but a drain is red-scale, no drain at all yellow-scale (Phobos).
inline UiColor power_delta_color(int output, int drain, UiColor green, UiColor yellow, UiColor red, UiColor grey,
                                 bool blackout, double condition_yellow = 0.75, double condition_red = 1.0)
{
    if (blackout) return grey;
    const double percentage = output != 0
        ? static_cast<double>(drain) / static_cast<double>(output)
        : drain != 0 ? condition_red * 2.0 : condition_yellow;
    if (percentage < condition_yellow) return green;
    if (percentage <= condition_red) return yellow;
    return red;
}

// The weeds counter: the owned weeds' total, truncated to an int as Phobos does.
inline std::wstring weeds_counter_text(double amount)
{
    return std::to_wstring(static_cast<int>(amount));
}

// A counter's position from the sidebar's width, a base X and the SideExt offset.
inline UiPoint sidebar_counter_position(int sidebar_width, int base_x, UiPoint offset)
{
    return UiPoint{sidebar_width / 2 + base_x + offset.x, SIDEBAR_COUNTER_BASE_Y + offset.y};
}

// The producing-progress frame: the factory's progress over 54 steps scaled to
// the SHP's frames. -1 when there is nothing to draw (no factory or no frames).
// Clamped, so a progress past 54 never indexes past the shape.
inline int producing_progress_frame(int progress, int frames)
{
    if (frames <= 1 || progress < 0) return -1;
    int frame = static_cast<int>((static_cast<double>(progress) / 54.0) * (frames - 1));
    if (frame < 0) frame = 0;
    if (frame > frames - 1) frame = frames - 1;
    return frame;
}

// The credits indicator's per-frame step: MaxStep <= 0 keeps the game's step.
inline int credits_step_clamp(int current, int max_step)
{
    return max_step <= 0 ? current : std::min(current, max_step);
}

// The pause menu's background rectangle centred in the screen's area (Phobos
// InitSideRectangles_CenterBackground: 168 columns reserved on the right, 32
// rows for the command bar).
inline UiPoint center_pause_menu_background(int rect_width, int rect_height, int screen_width, int screen_height)
{
    return UiPoint{(screen_width - 168 - rect_width) / 2, (screen_height - 32 - rect_height) / 2};
}

// How many cameos one superweapon sidebar column holds. A pyramid's later
// columns are one shorter each.
inline int sw_column_capacity(int first_column, int column_index, bool pyramid)
{
    if (first_column <= 0) return 0;
    const int capacity = pyramid ? first_column - column_index : first_column;
    return capacity > 0 ? capacity : 0;
}

// The most cameos all superweapon sidebar columns can hold together.
inline int sw_max_buttons(int first_column, int max_columns, bool pyramid)
{
    if (first_column <= 0 || max_columns <= 0) return 0;
    if (!pyramid) return first_column * max_columns;
    const int columns = std::min(first_column, max_columns);
    return (first_column + (first_column - (columns - 1))) * columns / 2;
}

// The cameo order between two entries that differ only in PriorityHouses:
// -1 when a sorts first, 1 when b does, 0 when they tie (the caller then keeps
// the game's BuildType::SortsBefore order).
inline int sw_priority_compare(unsigned owner_bit, unsigned a_priority_houses, unsigned b_priority_houses)
{
    const bool a = (a_priority_houses & owner_bit) != 0;
    const bool b = (b_priority_houses & owner_bit) != 0;
    if (a == b) return 0;
    return a ? -1 : 1;
}

}  // namespace yr_ext
