// SPDX-License-Identifier: GPL-3.0-or-later
// Host regression test for platform/sdl/mod_catalog.hpp (the mods the app
// offers: manifest metadata, nested-folder roots, per-game selection). CI
// compiles it with g++.
#include "mod_catalog.hpp"

#include <cstdio>
#include <vector>

namespace {

int failures = 0;
#define CHECK(condition)                                                                 \
    do {                                                                                 \
        if (!(condition)) {                                                              \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition);     \
            ++failures;                                                                  \
        }                                                                                \
    } while (0)

using namespace mods;

// Every [Mod] field is read, in any case, with comments and blanks skipped.
void test_manifest()
{
    Info info;
    CHECK(parse_manifest("[Mod]\nId=mo\nName=Mental Omega\nDescription=The big one\nVersion=3.3.6\n"
                         "Game=yr\nRequires=phobos, ares\n", info));
    CHECK(info.id == "mo");
    CHECK(info.name == "Mental Omega");
    CHECK(info.description == "The big one");
    CHECK(info.version == "3.3.6");
    CHECK(info.game == "yr");
    CHECK(info.requires_ext == "phobos, ares");
    CHECK(runs_yuri(info.game));
    // Game= against the game that will run (the native start's check, not only
    // the launcher's list filter): known values are exact, unknown runs in both.
    CHECK(runs_in_game("yr", true) && !runs_in_game("yr", false));
    CHECK(!runs_in_game("ra2", true) && runs_in_game("ra2", false));
    CHECK(runs_in_game("", true) && runs_in_game("", false));
    CHECK(runs_in_game("both", true) && runs_in_game("both", false));
    CHECK(!runs_in_game("something", true) && !runs_in_game("something", false));   // unknown: refused
    CHECK(known_game("something") == false && known_game("yuri") && known_game(""));
    CHECK(runs_in_game(" Yuri ", true) && !runs_in_game(" Yuri ", false));
    // Case, a BOM, comments and an empty value.
    Info other;
    CHECK(parse_manifest("\xEF\xBB\xBF; a comment\n  [mod]  \n  name = Lower Case  \nversion=\n", other));
    CHECK(other.name == "Lower Case");
    CHECK(other.version.empty());
    CHECK(!runs_yuri(other.game));   // unknown: both, so Red Alert 2's answer
    // Another section's keys are not the mod's, and no [Mod] is false.
    Info none;
    CHECK(!parse_manifest("[Other]\nName=X\n", none));
    CHECK(!parse_manifest("", none));
    CHECK(none.name.empty());
}

// The single child folder of an archive zipped one level deep.
void test_root()
{
    CHECK(single_child_folder({"Readme.txt", "Mod/"}) == "");
    CHECK(single_child_folder({"Mod/", "Other/"}) == "");
    CHECK(single_child_folder({"Mod/"}) == "Mod");
    CHECK(single_child_folder({"./", "Mod/", "../"}) == "Mod");
    CHECK(single_child_folder({}) == "");
    CHECK(mod_root("Mods/X", {"Mod/"}) == "Mods/X/Mod");
    CHECK(mod_root("Mods/X", {"rules.ini", "Mod/"}) == "Mods/X");
    CHECK(mod_root("Mods/X", {"0/"}) == "Mods/X/0");
    // The save folder's identity is the chosen folder, not the resolved root.
    CHECK(mod_identity("MyMod") == "MyMod");
    CHECK(mod_identity("Mods/MyMod/") == "MyMod");
    CHECK(mod_identity("/sdcard/Documents/Ra2Native/Mods/MyMod") == "MyMod");
    CHECK(mod_identity("C:\\Mods\\MyMod\\") == "MyMod");
    CHECK(mod_identity("") == "");
    CHECK(mod_identity("..") == "");
    CHECK(mod_identity("/") == "");
}

// Only malformed or wrong-game manifests block launch. Missing extension
// layers remain in the resolution as a visible testing warning.
void test_refusal()
{
    Extensions all;
    all.phobos = all.ares = true;
    Preferences prefs;
    Resolution state;
    Info info;
    info.game = "yr";
    info.requires_ext = "phobos";
    CHECK(mod_refusal("M", info, true, all, prefs, state).empty());
    CHECK(state.phobos && state.ares);
    info.game = "weird";
    CHECK(mod_refusal("M", info, true, all, prefs, state).find("unknown Game=") != std::string::npos);
    info.game = "ra2";
    CHECK(mod_refusal("M", info, true, all, prefs, state).find("another game") != std::string::npos);
    info.game = "yr";
    info.requires_ext = "ares";
    Extensions noAres;
    noAres.phobos = true;
    std::string refusal = mod_refusal("M", info, true, noAres, prefs, state);
    CHECK(refusal.empty());
    CHECK(state.refused() && state.missing == std::vector<std::string>{"ares"});
}

// Each game keeps its own selection.
void test_selection()
{
    CHECK(selection_key(true) == "mod_yr");
    CHECK(selection_key(false) == "mod_ra2");
    CHECK(selection_key(true) != selection_key(false));
    // A present key is the choice even when empty; only a missing one migrates.
    CHECK(selection(true, "", "Old Mod") == "");
    CHECK(selection(true, "New Mod", "Old Mod") == "New Mod");
    CHECK(selection(false, "", "Old Mod") == "Old Mod");
    CHECK(selection(false, "", "").empty());
}

// A requirement the build does not offer is named; the ones it has are not.
void test_requirements()
{
    Extensions none;
    CHECK(missing_requirements("", none).empty());
    CHECK(missing_requirements("phobos", none) == std::vector<std::string>{"phobos"});
    Extensions phobos;
    phobos.phobos = true;
    CHECK(missing_requirements("Phobos", phobos).empty());
    CHECK(missing_requirements("phobos, ares", phobos) == std::vector<std::string>{"ares"});
    CHECK(missing_requirements("ares, phobos, unknown-thing", phobos)
          == (std::vector<std::string>{"ares", "unknown-thing"}));
    Extensions both;
    both.phobos = both.ares = true;
    CHECK(missing_requirements("ares,phobos", both).empty());
    // "base" is the game itself (the Ares mods' mod.ini says Requires=base).
    CHECK(missing_requirements("base", none).empty());
    CHECK(missing_requirements("base, ares", none) == std::vector<std::string>{"ares"});
}

// The layers a mod's own shipped DLLs name (PLANTOMODS M2): exact tokens, added
// once, independent of the manifest.
void test_shipped_layers()
{
    CHECK(names_requirement("base, ares", "ares"));
    CHECK(!names_requirement("aresx", "ares"));
    CHECK(!names_requirement("base", "ares"));
    CHECK(with_shipped_layers("base", true, false) == "base, ares");
    CHECK(with_shipped_layers("Ares, base", true, false) == "Ares, base");
    CHECK(with_shipped_layers("", false, true) == "phobos");
    CHECK(with_shipped_layers("aresx", true, false) == "aresx, ares");
    CHECK(with_shipped_layers("base", true, true) == "base, ares, phobos");
}

// The effective-state matrix (PLANTOMODS M0.2).
void test_resolution()
{
    Extensions phobos_apk;
    phobos_apk.phobos = true;
    Extensions both_apk;
    both_apk.phobos = both_apk.ares = true;
    Extensions none;
    Preferences on;                      // both on (the defaults)
    Preferences off_phobos = on;
    off_phobos.phobos = false;
    Preferences off_ares = on;
    off_ares.ares = false;
    Preferences off_both;
    off_both.phobos = off_both.ares = false;

    Info base;
    Info need_phobos;
    need_phobos.requires_ext = "phobos";
    Info need_ares;
    need_ares.requires_ext = "ares";
    Info need_both;
    need_both.requires_ext = "phobos, ares";

    // None (vanilla): both off whatever the preferences, nothing refused.
    for (Preferences const &p : {on, off_phobos, off_ares, off_both}) {
        Resolution r = resolve_selection(false, base, both_apk, p);
        CHECK(!r.phobos && !r.ares && !r.refused());
    }
    // Base-only mod: each layer on when the build has it and the switch is on.
    {
        Resolution r = resolve_selection(true, base, phobos_apk, on);
        CHECK(r.phobos && !r.ares && !r.refused());
    }
    {
        Resolution r = resolve_selection(true, base, both_apk, on);
        CHECK(r.phobos && r.ares && !r.refused());
    }
    {
        Resolution r = resolve_selection(true, base, both_apk, off_phobos);
        CHECK(!r.phobos && r.ares && !r.refused());
    }
    {
        Resolution r = resolve_selection(true, base, both_apk, off_ares);
        CHECK(r.phobos && !r.ares && !r.refused());
    }
    {
        Resolution r = resolve_selection(true, base, both_apk, off_both);
        CHECK(!r.phobos && !r.ares && !r.refused());
    }
    // A required layer switched off or absent refuses the mod.
    {
        Resolution r = resolve_selection(true, need_phobos, both_apk, off_phobos);
        CHECK(r.refused() && r.missing == std::vector<std::string>{"phobos"} && !r.phobos);
    }
    {
        Resolution r = resolve_selection(true, need_ares, both_apk, off_ares);
        CHECK(r.refused() && r.missing == std::vector<std::string>{"ares"} && !r.ares);
    }
    {
        Resolution r = resolve_selection(true, need_ares, phobos_apk, on);
        CHECK(r.refused() && r.missing == std::vector<std::string>{"ares"} && !r.ares);
    }
    {
        Resolution r = resolve_selection(true, need_both, both_apk, on);
        CHECK(!r.refused() && r.phobos && r.ares);
    }
    {
        Resolution r = resolve_selection(true, need_both, both_apk, off_ares);
        CHECK(r.refused() && r.missing == std::vector<std::string>{"ares"});
    }
    // Red Alert 2 host: neither layer compiled in, so a YR mod needing one is
    // refused; a base-only mod runs with both off.
    {
        Resolution r = resolve_selection(true, base, none, on);
        CHECK(!r.phobos && !r.ares && !r.refused());
    }
    {
        Resolution r = resolve_selection(true, need_phobos, none, on);
        CHECK(r.refused() && r.missing == std::vector<std::string>{"phobos"});
    }
}

}  // namespace

int main()
{
    test_manifest();
    test_root();
    test_selection();
    test_refusal();
    test_requirements();
    test_shipped_layers();
    test_resolution();
    if (failures) {
        std::fprintf(stderr, "mod catalog: %d check(s) failed\n", failures);
        return 1;
    }
    std::printf("mod catalog: all checks passed\n");
    return 0;
}
