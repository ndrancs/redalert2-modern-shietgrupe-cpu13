// SPDX-License-Identifier: GPL-3.0-or-later
// The engine side of the extension layer (batch B1, PHOBOS-PORT-PLAN.md): the
// IniSource adapter over the game's INIClass, and the rules load pass that the
// scenario start runs right after Rule->Initialize (the call is a fixup of the
// scenario unit, yr/fixups.json).
#pragma once

#include <string>
#include <vector>

#include "ini.h"
#include "yr_ext.hpp"

namespace yr_ext {

// INIClass as the extension layer's IniSource: read() is Get_String (a missing
// key gives the empty string), entries() walks Entry_Count/Get_Entry, which is
// the section's file order.
class EngineIniSource : public IniSource {
public:
    explicit EngineIniSource(INIClass const &ini) : ini_(ini) {}
    std::string read(std::string const &section, std::string const &key) const override
    {
        char buffer[1024];
        ini_.Get_String(section.c_str(), key.c_str(), "", buffer, sizeof(buffer));
        return buffer;
    }
    std::vector<std::string> entries(std::string const &section) const override
    {
        std::vector<std::string> names;
        for (int i = 0, count = ini_.Entry_Count(section.c_str()); i < count; ++i) {
            char const *entry = ini_.Get_Entry(section.c_str(), i);
            if (entry) names.push_back(entry);
        }
        return names;
    }

private:
    INIClass const &ini_;
};

}  // namespace yr_ext

// The rules load pass: fills the extension registries from the rules INI.
void YR_Ext_Load_Rules(CCINIClass & ini);
