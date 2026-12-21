// SPDX-License-Identifier: GPL-3.0-or-later
// LaserTrail (Phobos batch B6c): a techno's fading trail of past positions, one
// trail per attached LaserTrail type (Phobos src/New/Entity/LaserTrailClass and
// src/New/Type/LaserTrailTypeClass). Pure C++ (no game headers), host-tested by
// tests/yr_lasertrail_test.cpp; the host keeps the live trails per techno and
// the engine seam feeds each position and draws the segments.
#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include "yr_ext.hpp"

namespace yr_ext {

// What one [LaserTrailTypes] entry says. Only the line draw is ported: a Beam
// or Bolt type keeps its colour and history but draws as a line (a tracker
// limitation, not a silent change of the type's data).
struct LaserTrailType {
    std::string name;
    int draw_type = 0;             // DrawType: 0 = line, 1 = beam, 2 = bolt
    bool house_color = false;     // IsHouseColor
    bool alternate_color = false; // IsAlternateColor
    int red = 255, green = 255, blue = 255; // Color
    int thickness = 1;            // Thickness (the line draw is one pixel)
    int fade_duration = 12;       // FadeDuration, in frames
    int segment_length = 0;       // SegmentLength (0: use the stored positions)
    bool ignore_vertical = false; // IgnoreVertical
};

// One recorded position and how many updates ago it was recorded.
struct TrailPoint {
    int x = 0, y = 0, z = 0;
    int age = 0;
};

// One live trail: the type index and the positions still fading, oldest first.
struct LaserTrail {
    int type = -1;
    std::vector<TrailPoint> points;
};

// Ages every point, appends the new position, and drops the points older than
// the type's fade duration (Phobos LaserTrailClass::AI).
inline void trail_update(LaserTrail &trail, int x, int y, int z, int fade_duration)
{
    if (fade_duration < 0) fade_duration = 0;
    for (TrailPoint &point : trail.points) ++point.age;
    trail.points.push_back(TrailPoint{x, y, z, 0});
    size_t drop = 0;
    while (drop < trail.points.size() && trail.points[drop].age > fade_duration) ++drop;
    if (drop) trail.points.erase(trail.points.begin(), trail.points.begin() + (std::ptrdiff_t)drop);
}

// The names of a comma-separated LaserTrail.Types list: trimmed, empty ones out.
inline std::vector<std::string> split_trail_types(std::string const &list)
{
    std::vector<std::string> names;
    size_t at = 0;
    while (at <= list.size()) {
        size_t comma = list.find(',', at);
        if (comma == std::string::npos) comma = list.size();
        size_t first = at, last = comma;
        while (first < last && (list[first] == ' ' || list[first] == '\t')) ++first;
        while (last > first && (list[last - 1] == ' ' || list[last - 1] == '\t')) --last;
        if (last > first) names.push_back(list.substr(first, last - first));
        at = comma + 1;
    }
    return names;
}

// The registry indices a name list resolves to: an unknown name is skipped (a
// mod that removed a type keeps the others).
inline std::vector<int> resolve_trail_types(std::vector<std::string> const &names, Enumerable<LaserTrailType> const &registry)
{
    std::vector<int> types;
    for (std::string const &name : names) {
        LaserTrailType const *type = registry.find(name);
        if (!type) continue;
        for (size_t i = 0; i < registry.size(); ++i)
            if (&registry.at(i) == type) {
                types.push_back((int)i);
                break;
            }
    }
    return types;
}

}  // namespace yr_ext
