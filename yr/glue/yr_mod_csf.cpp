// SPDX-License-Identifier: GPL-3.0-or-later
// Load numbered mod CSF layers after the engine registers expansion MIXes.
#include <stdio.h>
#include <stddef.h>

#include "ccfile.h"
#include "ra2port/mod_csf_bridge.h"

void Yr_Load_Mod_CSF_Layers()
{
    if (!ra2port_mod_active()) return;
    int loaded = 0;
    for (unsigned index = 0; index < 100; ++index) {
        char name[32];
        sprintf(name, "stringtable%02u.csf", index);
        CCFileClass file(name);
        if (!file.Is_Available(0)) continue;
        int size = file.Size();
        if (size < 24 || size > 64 * 1024 * 1024) {
            fprintf(stderr, "mod: refusing CSF layer %s with size %d\n", name, size);
            continue;
        }
        unsigned char *bytes = new unsigned char[size];
        if (!bytes) continue;
        if (file.Read(bytes, size) != size) {
            fprintf(stderr, "mod: short read from CSF layer %s\n", name);
            delete [] bytes;
            continue;
        }
        if (ra2port_add_mod_csf_deferred(bytes, static_cast<unsigned int>(size), name)) ++loaded;
        delete [] bytes;
    }
    ra2port_finish_mod_csf();
    fprintf(stderr, "mod: CSF batch merge complete (%d layers)\n", loaded);
}
