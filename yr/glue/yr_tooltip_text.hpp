// SPDX-License-Identifier: GPL-3.0-or-later
// Tooltip model (Phobos batch B7c): the pure text and placement decisions of
// Phobos's extended cameo tooltips and timer labels (pinned tree
// src/Misc/PhobosToolTip.cpp and src/Misc/Hooks.UI.cpp). Pure C++ (no game
// headers), host-tested by tests/yr_tooltip_text_test.cpp; the CCToolTip seam
// draws the buffer at the position these functions return.
#pragma once

#include <algorithm>
#include <string>

#include "yr_sidebar_ui.hpp"

namespace yr_ext {

// A tick count in seconds: game ticks are 15 a second; RealTimeTimers uses the
// measured frame rate (adaptive), the game speed, or CustomGS. A denominator of
// zero is treated as one, where Phobos would divide by zero.
inline int tick_time_to_seconds(int tick_time, bool real_time, bool adaptive, int fps, int game_speed,
                                bool custom_game_speed = false)
{
    if (!real_time) return tick_time / 15;
    if (adaptive || game_speed == 0 || custom_game_speed)
        return tick_time / std::max(fps, 1);
    return tick_time / std::max(60 / std::max(game_speed, 1), 1);
}

// Seconds as mm:ss, both padded to two digits.
inline std::wstring format_mm_ss(int seconds)
{
    if (seconds < 0) seconds = 0;
    std::wstring text;
    const int minutes = seconds / 60;
    if (minutes < 10) text += L"0";
    text += std::to_wstring(minutes);
    text += L":";
    if (seconds % 60 < 10) text += L"0";
    text += std::to_wstring(seconds % 60);
    return text;
}

// A techno cameo tooltip: name, cost and build time, power when nonzero, then
// the UI description. The labels are the game's own ([ToolTips] CostLabel and
// friends).
inline std::wstring techno_tooltip(std::wstring const &name, int cost, int build_seconds, int power,
                                  std::wstring const &description, std::wstring const &cost_label,
                                  std::wstring const &time_label, std::wstring const &power_label)
{
    std::wstring text = name;
    text += L"\n";
    if (cost < 0) text += L"+";
    text += cost_label;
    text += std::to_wstring(cost < 0 ? -static_cast<long long>(cost) : cost);
    text += L" ";
    text += time_label;
    text += format_mm_ss(build_seconds);

    if (power != 0) {
        text += L" ";
        text += power_label;
        if (power > 0) text += L"+";
        text += std::to_wstring(power);
    }

    if (!description.empty()) {
        text += L"\n";
        text += description;
    }
    return text;
}

// The two %d of a shots format string ("Shots: %d/%d") filled in order. Any
// other conversion is left as written.
inline std::wstring format_shots(std::wstring const &format, int remaining, int total)
{
    std::wstring text;
    int values[2] = {remaining, total};
    int used = 0;
    for (size_t i = 0; i < format.size(); ++i) {
        if (format[i] == L'%' && i + 1 < format.size() && format[i + 1] == L'd') {
            text += std::to_wstring(used < 2 ? values[used] : 0);
            ++used;
            ++i;
        } else {
            text += format[i];
        }
    }
    return text;
}

// A superweapon cameo tooltip: name, money amount when nonzero, recharge time,
// remaining shots, then the UI description. The first line after the name is
// unprefixed; later ones get a leading space, as Phobos composes them.
inline std::wstring super_tooltip(std::wstring const &name, int money_amount, int recharge_seconds,
                                 int shots_remaining, int shots_total, std::wstring const &shots_format,
                                 std::wstring const &description, std::wstring const &cost_label,
                                 std::wstring const &time_label)
{
    std::wstring text = name;
    bool show = false;

    if (const int cost = money_amount < 0 ? -static_cast<long long>(money_amount) : money_amount) {
        text += L"\n";
        if (money_amount > 0) text += L"+";
        text += cost_label;
        text += std::to_wstring(cost);
        show = true;
    }

    if (recharge_seconds > 0) {
        if (!show) text += L"\n";
        text += show ? L" " : L"";
        text += time_label;
        text += format_mm_ss(recharge_seconds);
        show = true;
    }

    if (shots_total > 0) {
        if (!show) text += L"\n";
        text += show ? L" " : L"";
        text += format_shots(shots_format, shots_remaining, shots_total);
    }

    if (!description.empty()) {
        text += L"\n";
        text += description;
    }
    return text;
}

// The tooltip's Y, kept inside the view above the bottom bar: a box taller than
// the room moves up by its excess, then never above the top.
inline int clamp_tooltip_y(int y, int height, int view_height, int bottom_bar = 32)
{
    const int max_height = view_height - bottom_bar;
    if (height > max_height) y += max_height - height;
    if (y < 0) y = 0;
    return y;
}

// The tooltip's text width: the configured maximum, or the view's width.
inline int tooltip_max_width(int configured, int view_width)
{
    return configured > 0 ? configured : view_width;
}

// The right padding when the width is constrained (Phobos takes five pixels
// back so the text does not touch the border).
inline int tooltip_padding(int padding, int configured_max_width)
{
    return configured_max_width > 0 ? padding - 5 : padding;
}

// An anchored cameo tooltip beside the sidebar: its X just left of the sidebar.
inline int anchored_tooltip_x(int sidebar_bounds_x, int rect_width)
{
    return sidebar_bounds_x - rect_width - 2;
}

// The planning-path visibility test (Phobos Fake_HouseIsAlliedWith): the path
// shows in singleplayer when enabled, and the house otherwise behaves as allied
// when it is the current player's or allied.
inline bool house_allied_with_current(bool show_planning_path, bool singleplayer, bool controlled_by_current,
                                      bool allied)
{
    return (show_planning_path && singleplayer) || controlled_by_current || allied;
}

}  // namespace yr_ext
