// SPDX-License-Identifier: GPL-3.0-or-later
// Mods in the app (lane C16, mod support level 3): platform/sdl/mod_import.cpp.
#pragma once
#include <atomic>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "mod_catalog.hpp"

namespace mods {

// How an import in progress can be watched and stopped: a cancellation
// flag (checked between chunks) and a progress callback (bytes written of
// the archive's declared total). Both optional.
struct ImportControl {
    std::atomic<bool> *cancel = nullptr;
    void (*progress)(void *user, uint64_t done, uint64_t total) = nullptr;
    void *user = nullptr;
};

// Unpacks each <name>.zip in mods_dir into mods_dir/<name> unless that folder exists,
// streaming into a private staging folder and publishing it with one rename; the archive
// is kept as <name>.zip.imported once done, so a removed mod is not reinstalled. Returns
// how many were unpacked. A failed or cancelled import keeps its archive for a retry.
int import_zips(const std::string &mods_dir, ImportControl *control = nullptr);
// The mod's mod.ini [Mod] Name= and Description= (each left as it is when absent); false without one.
bool manifest(const std::string &mod_dir, std::string *name, std::string *description);
// Every [Mod] field of the mod's mod.ini into info (the caller's values stay when absent),
// plus the layers its shipped ares.dll/phobos.dll name; whether the folder says anything
// about itself (a readable mod.ini or a layer DLL).
bool mod_info(const std::string &mod_dir, Info &info);

// The mod's mod.ini text (any case of the file name); false when there is none.
bool mod_ini_text(const std::string &mod_dir, std::string &text);
// The mod's [Renames] as from/to pairs (patterns kept: '#' is a digit), for the
// file resolver (ra2port::set_mod_renames). False when the mod renames nothing.
bool mod_renames(const std::string &mod_dir, std::vector<std::pair<std::string, std::string>> &out);
// Loose stringtable00.csf ... stringtable99.csf files, sorted by index.
// Ambiguous names, links, oversized or unreadable files are skipped and logged.
bool mod_csf_tables(const std::string &mod_dir, std::vector<std::pair<std::string, std::string>> &out);

// The real root of an unpacked mod folder (mod_catalog.hpp's mod_root, repeated
// up to three levels: an archive may hold a folder inside a folder).
std::string mod_root_of(const std::string &folder);
}  // namespace mods
