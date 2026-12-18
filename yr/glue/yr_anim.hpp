// SPDX-License-Identifier: GPL-3.0-or-later
// AnimType extensions (Phobos batch B6c): the draw offset the engine does not
// have (it has YDrawOffset only), read from the type's ArtINI section by the
// AnimTypeClass::Read_INI seam. Pure C++ (no game headers), host-tested by
// tests/yr_anim_test.cpp; the host caches it per AnimTypeClass pointer and the
// draw seams read it.
#pragma once

#include <string>

#include "yr_ext.hpp"

namespace yr_ext {

struct AnimTypeExtData {
    bool has_x_offset = false;
    int x_offset = 0;
    bool crater_destroy_tiberium_present = false;
    bool crater_destroy_tiberium = false;
    bool detached_report_present = false;
    int detached_report = -1;
};

// One type's XDrawOffset ("12", "-3", empty for absent), Crater.DestroyTiberium
// ("true"/"false", empty for absent: the [General] default then applies) and
// DetachedReport (a voice index, empty for absent).
inline AnimTypeExtData anim_ext_from_strings(std::string const &x_offset,
                                             std::string const &crater_destroy_tiberium = std::string(),
                                             std::string const &detached_report = std::string())
{
    AnimTypeExtData out;
    if (!x_offset.empty()) {
        out.has_x_offset = true;
        out.x_offset = parse_int(x_offset, 0);
    }
    if (!crater_destroy_tiberium.empty() && crater_destroy_tiberium != "<none>") {
        out.crater_destroy_tiberium_present = true;
        out.crater_destroy_tiberium = parse_bool(crater_destroy_tiberium, false);
    }
    if (!detached_report.empty() && detached_report != "<none>") {
        out.detached_report_present = true;
        out.detached_report = parse_int(detached_report, -1);
    }
    return out;
}

}  // namespace yr_ext
