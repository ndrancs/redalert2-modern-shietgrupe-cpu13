// SPDX-License-Identifier: GPL-3.0-or-later
// Digital display model (Phobos batch B7c): the pure text, colour, anchor and
// visibility decisions of Phobos's [DigitalDisplayTypes] (pinned tree
// src/New/Type/DigitalDisplayTypeClass.cpp and src/Ext/Techno/Body.Visuals.cpp).
// Pure C++ (no game headers), host-tested by tests/yr_digital_display_test.cpp;
// the Techno pips seam draws the text or shape at the position these functions
// return.
#pragma once

#include <algorithm>
#include <string>

#include "yr_sidebar_ui.hpp"

namespace yr_ext {

// DigitalDisplayTypes ShowType flags (Phobos DisplayShowType).
enum {
    DIGITAL_SHOW_NONE = 0x0,
    DIGITAL_SHOW_HOVER = 0x1,
    DIGITAL_SHOW_SELECTED = 0x2,
    DIGITAL_SHOW_IDLE = 0x4,
    DIGITAL_SHOW_SELECT = DIGITAL_SHOW_HOVER | DIGITAL_SHOW_SELECTED,
    DIGITAL_SHOW_ALL = DIGITAL_SHOW_HOVER | DIGITAL_SHOW_SELECTED | DIGITAL_SHOW_IDLE
};

// Anchor.Vertical (Phobos VerticalPosition).
enum {
    DIGITAL_ANCHOR_TOP = 0,
    DIGITAL_ANCHOR_CENTER = 1,
    DIGITAL_ANCHOR_BOTTOM = 2
};

// Anchor.Building (Phobos BuildingSelectBracketPosition).
enum {
    DIGITAL_BUILDING_TOP = 0,
    DIGITAL_BUILDING_LEFT_TOP = 1,
    DIGITAL_BUILDING_LEFT_BOTTOM = 2,
    DIGITAL_BUILDING_BOTTOM = 3,
    DIGITAL_BUILDING_RIGHT_BOTTOM = 4,
    DIGITAL_BUILDING_RIGHT_TOP = 5
};

// InfoType values that matter to placement (Phobos DisplayInfoType).
enum {
    DIGITAL_INFO_HEALTH = 0,
    DIGITAL_INFO_SHIELD = 1
};

// The pips height a shield adds above the health bar.
enum { DIGITAL_PIPS_HEIGHT = 4 };

// value/max as a 0..1+ ratio. A zero maximum reads as full, never a division.
inline double digital_ratio(int value, int max_value)
{
    return max_value == 0 ? 1.0 : static_cast<double>(value) / static_cast<double>(max_value);
}

// The display text: a timer (m:ss or h:mm:ss), a percentage, the bare value
// when the maximum is hidden, or value/max.
inline std::wstring digital_text(int value, int max_value, bool percentage, bool hide_max_value, bool value_as_timer)
{
    if (value_as_timer) {
        const int minute = value / 60;
        const int hour = minute / 60;
        std::wstring text;
        if (hour) {
            text += std::to_wstring(hour);
            text += L":";
        }
        if (hour && minute % 60 < 10) text += L"0";
        text += std::to_wstring(minute % 60);
        text += L":";
        if (value % 60 < 10) text += L"0";
        text += std::to_wstring(value % 60);
        return text;
    }
    if (percentage) {
        std::wstring text = std::to_wstring(static_cast<int>(digital_ratio(value, max_value) * 100));
        text += L"%";
        return text;
    }
    if (hide_max_value) return std::to_wstring(value);
    std::wstring text = std::to_wstring(value);
    text += L"/";
    text += std::to_wstring(max_value);
    return text;
}

// The colour by health ratio: at or below ConditionRed red, at or below
// ConditionYellow yellow, else green (Phobos Damageable::Get).
inline UiColor digital_color(double ratio, UiColor green, UiColor yellow, UiColor red,
                             double condition_yellow, double condition_red)
{
    if (ratio <= condition_red) return red;
    if (ratio <= condition_yellow) return yellow;
    return green;
}

// The offsets Draw applies before anchoring: the type's Offset, a shield delta
// (or the default -10 for a shield info type), and a building's pip-relative
// shift.
inline UiPoint digital_apply_offsets(UiPoint position, UiPoint offset, bool has_shield,
                                     bool shield_delta_set, UiPoint shield_delta, int info_type,
                                     bool is_building, int building_anchor)
{
    position.x += offset.x;
    position.y += offset.y;

    if (has_shield) {
        if (shield_delta_set) {
            position.x += shield_delta.x;
            position.y += shield_delta.y;
        } else if (info_type == DIGITAL_INFO_SHIELD) {
            position.y -= 10;
        }
    }

    if (is_building) {
        if (building_anchor == DIGITAL_BUILDING_TOP) {
            position.y -= 4;  // the building pips' height
        } else if (building_anchor == DIGITAL_BUILDING_LEFT_TOP || building_anchor == DIGITAL_BUILDING_LEFT_BOTTOM) {
            position.x -= 8;  // anchor to the left border of the pips
        }
    }
    return position;
}

// The anchor's vertical shift: a top anchor sits above the drawn extent and the
// shield pips.
inline int digital_anchor_y(int y, int anchor_vertical, int extent_height, bool has_shield)
{
    if (anchor_vertical == DIGITAL_ANCHOR_TOP)
        return y - extent_height - (has_shield ? DIGITAL_PIPS_HEIGHT : 0);
    return y;
}

// A horizontal shift for the text or shape alignment (Phobos TextAlign values
// 0 left, 0x100 center, 0x200 right).
inline int digital_align_x(int x, int align, int width, int spacing_x, bool shape_percentage_frame)
{
    if (align == 0x100) {
        return shape_percentage_frame ? x - width / 2 : x - spacing_x / 2;
    }
    if (align == 0x200) {
        return shape_percentage_frame ? x - width : x - spacing_x;
    }
    return x;
}

// The shape's percentage frame: the shape's frames scaled by the clamped ratio.
inline int digital_shape_frame(double ratio, int frames)
{
    if (frames <= 1) return 0;
    return static_cast<int>(std::min(std::max(ratio, 0.0), 1.0) * (frames - 1) + 0.5);
}

// Whether the display is shown for this object: the house visibility, the
// special-state veto, then the hover/selected/idle flags.
inline bool digital_can_show(unsigned show_type, bool hovering, bool selected, bool visible_to_house,
                             bool observer, bool visible_to_observer, bool visible_in_special_state,
                             bool in_special_state)
{
    if (observer) {
        if (!visible_to_observer) return false;
    } else if (!visible_to_house) {
        return false;
    }

    if (!visible_in_special_state && in_special_state) return false;

    const unsigned flags = show_type;
    if (flags == DIGITAL_SHOW_ALL) return true;

    unsigned current = DIGITAL_SHOW_NONE;
    if (hovering) current |= DIGITAL_SHOW_HOVER;
    if (selected) current |= DIGITAL_SHOW_SELECTED;

    if (current != DIGITAL_SHOW_NONE) return (current & flags) != 0;
    return (flags & DIGITAL_SHOW_IDLE) != 0;
}

}  // namespace yr_ext
