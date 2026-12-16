// SPDX-License-Identifier: GPL-3.0-or-later
// The mods the app offers (PLAN2.md section 6, the mod infrastructure): what a
// Mods/<name> folder says about itself, the real root of a mod an archive put
// one folder too deep, and which mod each game selected. Pure (no SDL, no
// filesystem), host-tested by tests/mod_catalog_test.cpp; mod_import.cpp does
// the I/O and main.cpp the launcher wiring.
#pragma once

#include <cctype>
#include <string>
#include <vector>

namespace mods {

// The metadata a mod's mod.ini may give, in its [Mod] section:
//   Name, Description, Version, Game (ra2, yr, both), Requires (phobos, ares, ...).
struct Info {
    std::string id;            // Id= (the mod's own name; the folder's when absent)
    std::string name;          // else the folder's name
    std::string description;
    std::string version;
    std::string game;          // empty when unknown
    std::string requires_ext;  // empty when none
};

namespace detail {

inline bool same_key(std::string const &a, char const *b)
{
    size_t i = 0;
    for (; i < a.size() && b[i]; ++i)
        if (std::tolower((unsigned char)a[i]) != std::tolower((unsigned char)b[i])) return false;
    return i == a.size() && !b[i];
}

inline std::string trimmed(std::string const &s)
{
    size_t a = 0, b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r' || s[a] == '\n')) ++a;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r' || s[b - 1] == '\n')) --b;
    return s.substr(a, b - a);
}

}  // namespace detail

// Reads [Mod] of a mod.ini's text. Returns false when there is no [Mod]
// section or none of the five keys is present (the info keeps its defaults).
inline bool parse_manifest(std::string const &text, Info &info)
{
    bool in_mod = false, found = false;
    size_t at = 0;
    while (at <= text.size()) {
        size_t end = text.find('\n', at);
        if (end == std::string::npos) end = text.size();
        std::string line = detail::trimmed(text.substr(at, end - at));
        at = end + 1;
        if (line.size() >= 3 && (unsigned char)line[0] == 0xEF && (unsigned char)line[1] == 0xBB
            && (unsigned char)line[2] == 0xBF)
            line = detail::trimmed(line.substr(3));
        if (line.empty() || line[0] == ';' || line[0] == '#') continue;
        if (line[0] == '[') {
            in_mod = detail::same_key(line, "[Mod]");
            continue;
        }
        size_t equals = line.find('=');
        if (!in_mod || equals == std::string::npos) continue;
        std::string key = detail::trimmed(line.substr(0, equals));
        std::string value = detail::trimmed(line.substr(equals + 1));
        if (value.empty()) continue;
        if (detail::same_key(key, "Id")) { info.id = value; found = true; }
        else if (detail::same_key(key, "Name")) { info.name = value; found = true; }
        else if (detail::same_key(key, "Description")) { info.description = value; found = true; }
        else if (detail::same_key(key, "Version")) { info.version = value; found = true; }
        else if (detail::same_key(key, "Game")) { info.game = value; found = true; }
        else if (detail::same_key(key, "Requires")) { info.requires_ext = value; found = true; }
    }
    return found;
}

// The game a mod's Game= names: true for Yuri's Revenge, false for Red Alert 2
// (an empty or unknown value runs in both, so it answers false).
inline bool runs_yuri(std::string const &game)
{
    return detail::same_key(detail::trimmed(game), "yr") || detail::same_key(detail::trimmed(game), "yuri");
}

// Whether a Game= value is one the catalog understands: empty (either game),
// "both", "ra2", "yr"/"yuri". An unknown value is never guessed at: the
// launcher marks it and the native start refuses it (PLANTOMODS M2).
inline bool known_game(std::string const &game)
{
    std::string g = detail::trimmed(game);
    return g.empty() || detail::same_key(g, "both") || detail::same_key(g, "ra2")
        || detail::same_key(g, "yr") || detail::same_key(g, "yuri");
}

// Whether a mod's Game= allows the game that will run (the launcher's runsIn):
// empty or "both" runs in either, "yr"/"yuri" and "ra2" are exact, and an
// unknown value allows neither. The native start is the authority, so it
// checks this before launching (PLANTOMODS M2), not only the launcher's filter.
inline bool runs_in_game(std::string const &game, bool yuri)
{
    if (!known_game(game)) return false;
    std::string g = detail::trimmed(game);
    if (g.empty() || detail::same_key(g, "both")) return true;
    if (detail::same_key(g, "yr") || detail::same_key(g, "yuri")) return yuri;
    return !yuri;   // ra2
}

// The extension layers a build offers, by the names a mod's Requires= lists.
struct Extensions {
    bool phobos = false;   // the native extension layer of this port
    bool ares = false;     // the optional personal Ares experiment
};

// The names in `requires_ext` (comma separated) the build does not offer:
// empty when the mod can run. "ares"/"phobos" are matched case-insensitively;
// "base" (the mod.ini of the Ares mods) is the game itself, always there; any
// other name is unknown and therefore missing.
std::vector<std::string> missing_requirements(std::string const &requires_ext, Extensions const &offered);

// The settings key of a game's mod choice: each game keeps its own.
inline std::string selection_key(bool yuri)
{
    return yuri ? "mod_yr" : "mod_ra2";
}

// The per-game mod choice (PLANTOMODS M2): a key present in the settings - even
// with an empty value - is the user's choice (empty is None); only a missing key
// falls back to the legacy single "mod". The launcher stores the migrated value,
// so a stale legacy key can never override an explicit None.
inline std::string selection(bool key_present, std::string const &current,
                             std::string const &legacy)
{
    return key_present ? current : legacy;
}

// Whether a Requires= list names `name` exactly (case-insensitive): "aresx" is
// not "ares" (PLANTOMODS M2, exact tokens, not substrings).
inline bool names_requirement(std::string const &requires_ext, char const *name)
{
    size_t at = 0;
    while (at <= requires_ext.size()) {
        size_t end = requires_ext.find(',', at);
        if (end == std::string::npos) end = requires_ext.size();
        if (detail::same_key(detail::trimmed(requires_ext.substr(at, end - at)), name)) return true;
        at = end + 1;
    }
    return false;
}

// Adds the layers a mod's own shipped DLLs name to its Requires=: a mod carrying
// ares.dll really needs Ares even when its mod.ini only says base (the Ares mods
// do), and one carrying phobos.dll needs Phobos. Only the file names are
// checked - the Windows DLL is never loaded - and the result does not depend on
// the manifest being valid or even present.
inline std::string with_shipped_layers(std::string requires_ext, bool has_ares_dll, bool has_phobos_dll)
{
    if (has_ares_dll && !names_requirement(requires_ext, "ares"))
        requires_ext += (requires_ext.empty() ? "" : ", ") + std::string("ares");
    if (has_phobos_dll && !names_requirement(requires_ext, "phobos"))
        requires_ext += (requires_ext.empty() ? "" : ", ") + std::string("phobos");
    return requires_ext;
}

inline std::vector<std::string> missing_requirements(std::string const &requires_ext, Extensions const &offered)
{
    std::vector<std::string> missing;
    size_t at = 0;
    while (at <= requires_ext.size()) {
        size_t end = requires_ext.find(',', at);
        if (end == std::string::npos) end = requires_ext.size();
        std::string name = detail::trimmed(requires_ext.substr(at, end - at));
        at = end + 1;
        if (name.empty()) continue;
        bool has = (detail::same_key(name, "phobos") && offered.phobos);
        has = has || (detail::same_key(name, "ares") && offered.ares);
        has = has || detail::same_key(name, "base");   // the game itself
        if (!has) missing.push_back(name);
    }
    return missing;
}

// The two layer preferences (the launcher's switches; both default on).
struct Preferences {
    bool phobos = true;
    bool ares = true;
};

// The effective per-run state of one start (PLANTOMODS M0.2):
//  - no mod chosen (vanilla, or Red Alert 2 with no YR mod): both layers off;
//  - a mod chosen: each layer on when the build has it and its preference is
//    on; a requirement the effective layers do not cover refuses the mod.
struct Resolution {
    bool phobos = false;
    bool ares = false;
    std::vector<std::string> missing;
    bool refused() const { return !missing.empty(); }
};

inline Resolution resolve_selection(bool has_mod, Info const &info,
                                    Extensions const &available, Preferences const &prefs)
{
    Resolution state;
    if (!has_mod) return state;
    state.phobos = available.phobos && prefs.phobos;
    state.ares = available.ares && prefs.ares;
    Extensions effective;
    effective.phobos = state.phobos;
    effective.ares = state.ares;
    state.missing = missing_requirements(info.requires_ext, effective);
    return state;
}

// Why a chosen mod cannot start in this run (empty when it can): an unknown or
// other-game Game=, or a requirement the effective layers do not provide.
// `resolution` is the effective state for the mod (filled even when refused).
// The launcher's list is not the authority: the app's start and the
// --mod/debug path both ask this right before launching (PLANTOMODS M2).
inline std::string mod_refusal(std::string const &name, Info const &info, bool yuri,
                               Extensions const &available, Preferences const &prefs,
                               Resolution &resolution)
{
    if (!known_game(info.game))
        return "The mod '" + name + "' has an unknown Game= value ('" + info.game + "').";
    if (!runs_in_game(info.game, yuri))
        return "The mod '" + name + "' is for another game (Game=" + info.game + ").";
    resolution = resolve_selection(true, info, available, prefs);
    if (!resolution.refused()) return std::string();
    std::string names;
    for (std::string const &missing : resolution.missing)
        names += (names.empty() ? "" : ", ") + missing;
    return "The mod '" + name + "' needs " + names + ", which this build does not provide with the current switches.";
}

// The folder's single child folder (its entry ending with '/'), else empty.
inline std::string single_child_folder(std::vector<std::string> const &children)
{
    std::string only;
    for (std::string const &entry : children) {
        if (entry.empty() || entry == "./" || entry == "../") continue;
        if (entry.back() != '/') return std::string();   // a file: this level is the root
        if (!only.empty()) return std::string();         // two folders
        only = entry.substr(0, entry.size() - 1);
    }
    return only;
}

// The real root of an unpacked mod: `folder` itself, or folder/<child> when it
// holds exactly one folder and nothing else (an archive zipped with its folder
// inside). The I/O side repeats it with the child's listing for deeper nesting.
inline std::string mod_root(std::string const &folder, std::vector<std::string> const &children)
{
    std::string child = single_child_folder(children);
    return child.empty() ? folder : folder + "/" + child;
}

// The stable identity of a mod choice for its save/settings folder: the last
// path component of what the player chose (Mods/<name>), never the innermost
// folder a nested archive resolved to - that changes with a mod's version and
// can collide between two mods. Empty for an empty choice, ".", ".." or a root.
inline std::string mod_identity(std::string const &choice)
{
    std::string path = detail::trimmed(choice);
    while (!path.empty() && (path.back() == '/' || path.back() == '\\')) path.pop_back();
    size_t slash = path.find_last_of("/\\");
    std::string name = slash == std::string::npos ? path : path.substr(slash + 1);
    if (name.empty() || name == "." || name == "..") return std::string();
    return name;
}

}  // namespace mods
