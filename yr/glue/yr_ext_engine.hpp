// SPDX-License-Identifier: GPL-3.0-or-later
// The engine side of the extension layer (batches B1 and B2, PHOBOS-PORT-PLAN.md):
// the IniSource adapter over the game's INIClass, the rules load pass that the
// scenario start runs right after Rule->Initialize, and the techno path hooks
// (creation, per-frame update, damage, destruction). The call sites are fixups of
// the scenario and techno units (yr/fixups.json).
#pragma once

#include <string>
#include <vector>

#include "ini.h"
#include "yr_ext.hpp"

class TechnoClass;

namespace yr_ext {

// INIClass as the extension layer's IniSource: read() is Get_String (a missing
// key gives the empty string), entries() walks Entry_Count/Get_Entry, which is
// the section's file order. The optional overlay (yr_ext_ini_file.hpp) is asked
// first for both, so a test or a mod INI can extend or replace the rules.
class EngineIniSource : public IniSource {
public:
    explicit EngineIniSource(INIClass const &ini, IniSource const *overlay = nullptr)
        : ini_(ini), overlay_(overlay) {}
    std::string read(std::string const &section, std::string const &key) const override
    {
        if (overlay_) {
            std::string value = overlay_->read(section, key);
            if (!value.empty()) return value;
        }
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
        if (overlay_)
            for (std::string const &name : overlay_->entries(section)) {
                bool seen = false;
                for (std::string const &had : names) if (had == name) seen = true;
                if (!seen) names.push_back(name);
            }
        return names;
    }

private:
    INIClass const &ini_;
    IniSource const *overlay_;
};

}  // namespace yr_ext

// The rules load pass: fills the extension registries and the per-type data from
// the rules INI (RA2_NATIVE_EXT_INI, when set, overlays it).
void YR_Ext_Load_Rules(CCINIClass & ini);

// The techno path (batch B2): AttachEffect types attached on creation, ticked
// each frame, applied to incoming damage and forgotten on destruction.
void YR_Ext_Techno_Init(TechnoClass * techno);
void YR_Ext_Techno_AI(TechnoClass * techno);
int YR_Ext_Techno_Damage(TechnoClass * techno, int damage);
void YR_Ext_Techno_Destroy(TechnoClass * techno);
