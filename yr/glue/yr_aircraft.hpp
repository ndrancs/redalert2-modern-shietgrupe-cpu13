// SPDX-License-Identifier: GPL-3.0-or-later
// AircraftType extensions (Phobos batch B6c): the CurleyShuffle override the
// aircraft attack mission reads (its four hooks all replace a read of
// Rule->IsCurleyShuffle in AircraftClass::Do_MISSION_ATTACK). Pure C++ (no game
// headers), host-tested by tests/yr_ext_host_test.cpp; the host caches it per
// TechnoTypeClass pointer and the seam reads it.
#pragma once

#include <string>

#include "yr_ext.hpp"

namespace yr_ext {

struct AircraftTypeExtData {
    bool has_curley_shuffle = false;
    int curley_shuffle = 0;
};

// One type's CurleyShuffle value (empty for absent; a bool in Phobos).
inline AircraftTypeExtData aircraft_ext_from_strings(std::string const &curley_shuffle)
{
    AircraftTypeExtData out;
    if (!curley_shuffle.empty()) {
        out.has_curley_shuffle = true;
        out.curley_shuffle = parse_bool(curley_shuffle, false) ? 1 : 0;
    }
    return out;
}

}  // namespace yr_ext
