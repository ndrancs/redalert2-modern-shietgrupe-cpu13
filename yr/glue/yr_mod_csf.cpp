// SPDX-License-Identifier: GPL-3.0-or-later
// Load numbered mod CSF layers after the engine registers expansion MIXes.
#include <cstdio>
#include <vector>

#include "ccfile.h"
#include "ra2port/mod_resources.hpp"
#include "ra2port/win32_port.hpp"

void Yr_Load_Mod_CSF_Layers()
{
    if (!ra2port::mod_dir()) return;
    for (unsigned index = 0; index < 100; ++index) {
        char name[32];
        std::snprintf(name, sizeof(name), "stringtable%02u.csf", index);
        CCFileClass file(name);
        if (!file.Is_Available(0)) continue;
        int size = file.Size();
        if (size < 24 || static_cast<size_t>(size) > ra2port::modres::kMaxCsfBytes) {
            std::fprintf(stderr, "mod: refusing CSF layer %s with size %d\n", name, size);
            continue;
        }
        std::vector<unsigned char> bytes(static_cast<size_t>(size));
        if (file.Read(bytes.data(), size) != size) {
            std::fprintf(stderr, "mod: short read from CSF layer %s\n", name);
            continue;
        }
        ra2port::add_mod_csf(bytes.data(), bytes.size(), name);
    }
}
