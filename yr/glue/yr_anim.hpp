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
};

// One type's XDrawOffset value ("12", "-3", empty for absent).
inline AnimTypeExtData anim_ext_from_strings(std::string const &x_offset)
{
    AnimTypeExtData out;
    if (!x_offset.empty()) {
        out.has_x_offset = true;
        out.x_offset = parse_int(x_offset, 0);
    }
    return out;
}

}  // namespace yr_ext
