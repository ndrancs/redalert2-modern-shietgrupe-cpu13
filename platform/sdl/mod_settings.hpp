// SPDX-License-Identifier: GPL-3.0-or-later
// The Enhancements page's Mod row and its Mod settings page (lane C16; native additions, not in the original):
// what the app (main.cpp) tells the page (platform/sdl/enhancements.cpp) about the mods and map packs it found,
// and what it does with the player's choice. Native app code, not game code.
#pragma once
#include <string>
#include <utility>
#include <vector>

namespace modsettings {

// A mod's game mode and its lobby options (ra2port::game_modes; Yuri's Revenge only).
struct Mode {
    std::string name, label;                                   // name: kept in the settings; label: shown
    std::vector<std::pair<std::string, std::string>> forced;   // option name -> the value the mode forces
};
struct Option {
    std::string name, label, tooltip;
    bool checkbox = true;              // else a drop-down of items
    std::vector<std::string> items;
    std::string def;                   // "true"/"false" or the drop-down's index
};
struct Mod {
    std::string folder, title, description;
    bool needs_ares = false;               // offered for partial-compatibility testing when Ares is absent
    std::vector<Mode> modes;                 // empty: no game modes
    std::vector<Option> options;
    std::string mode;                        // the mode chosen (a name in modes)
    std::vector<std::string> option_values;  // each option's value chosen (options order)
};
struct Pack {
    std::string folder, title, description;
};
struct Lists {
    std::vector<Mod> mods;
    std::vector<Pack> packs;
    std::vector<std::string> packs_on;       // the folders of the packs on (saved)
    int ares_missing = 0;                    // listed for testing, though Ares-dependent behavior is unavailable
};

// The app's side. Null functions: not offered here.
struct Host {
    Lists (*load)() = nullptr;               // the mods and packs found (again after an Add)
    std::string running;                     // the folder of the mod this game runs ("": none)
    std::vector<std::string> packs_running;  // the packs this game runs with
    bool restarts = true;                    // a new mod or pack list restarts the game (else: from the next start)
    bool game_modes = false;                 // the game merges game modes (Yuri's Revenge)
    // Saves the choice: the mod, the packs on, and each mod's game mode and option values (mods as edited).
    // Starts the game again when the mod or the packs differ from the running ones: the app relaunched (the Mac), or
    // the game ended at its main menu and started again in the same process (the combined app on iOS). Returns true
    // when that restart waits for the main menu (the Options dialog is then closed).
    bool (*apply)(const std::string &mod, const std::vector<std::string> &packs, const std::vector<Mod> &mods) = nullptr;
    // The Mod settings page's two buttons (the Enhancements page's Original and Enhanced slots): an Add for a
    // mod or a map pack (a folder, an archive, or either), "" for none. add(i) returns at once; the page is filled
    // again when the copy is done (ra2_enhancements_mods_changed).
    std::string add_label[2];
    void (*add)(int which) = nullptr;
    // Adds the folder or archive at path into Mods or MapPacks (kind; null: by what it holds), as add does once a
    // path is picked. Tests (RA2_NATIVE_TEST_MODS_IMPORT).
    void (*add_path)(const std::string &path, const char *kind) = nullptr;
    // The folder mods and map packs are added to, said on the page ("" for none).
    std::string where;
};

}  // namespace modsettings

// platform/sdl/enhancements.cpp
void ra2_enhancements_mods(const modsettings::Host &host);
// An Add finished (a mod or a pack copied in): the Mod settings page reads the lists again and is filled again.
void ra2_enhancements_mods_changed();
// An Add's result said on the Mod settings page (the line under its rows) until the page is left ("": none).
void ra2_enhancements_mods_notice(const std::string &text);
