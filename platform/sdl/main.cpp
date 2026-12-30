// SPDX-License-Identifier: GPL-3.0-or-later
// Native host entry (SDL3, as the earlier native reconstruction chose). It owns
// the process, the window and the event pump, then will hand control to the
// recovered WinMain (0x0068E280) once the tree links; the recovered code keeps
// its own main loop and calls back into the platform through the Win32 /
// DirectDraw / DirectSound seams in native/port. Until WinMain links, this
// opens the 800x600 window the original creates and pumps events, so the
// platform layer can be exercised alone.
//
// Game data comes from the user's installation at run time (--data-dir or
// RA2_DATA_DIR); nothing from it is built in.
#include <random>
#include <SDL3/SDL.h>
// On iOS SDL's own main starts UIKit and calls this file's main (as SDL_main) on
// the main thread; elsewhere main stays the program's entry (Scout1247). On
// Windows SDL would supply WinMain, the recovered game's own entry point: main
// stays the entry there too.
// An engine bundle of the combined app (lane Y5, RA2_NATIVE_ENGINE; engine_api.h): the thin
// host owns the process entry; this file's main becomes the bundle's ra2_engine_main.
#if defined(_WIN32) || defined(RA2_NATIVE_ENGINE)
#define SDL_MAIN_HANDLED 1
#endif
#include <SDL3/SDL_main.h>
#ifdef RA2_NATIVE_ENGINE
#include "engine_api.h"
#endif
#include <stdio.h>
#include <stdlib.h>
#ifdef __APPLE__
#include <TargetConditionals.h>
#endif
#include "ra2port/win32_port.hpp"
#include "ra2port/game_modes.hpp"
#include "ra2port/ext_activation.hpp"
#include "mod_import.hpp"
#include "mod_settings.hpp"
#include <dirent.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <string>
#include <vector>
#include <algorithm>

#ifdef RA2_NATIVE_GAME
// The recovered entry point (0x0068E280). Not yet in the tree: with
// RA2_NATIVE_LINK_CLOSURE it resolves to a trap that names it.
struct HINSTANCE__;
// Host-owned launcher protocol strings. The address-labelled engine globals for these values
// are storage slots in the reconstructed data image, zero until loaded and later native pointers.
constexpr char kLauncherMutexName[] = "48BC11BD-C4D7-466b-8A31-C6ABBAD47B3E";
// WinMain also probes the launcher-process mutex before it accepts the 0xBEEF mapping response.
constexpr char kLauncherProcessMutexName[] = "01AF9993-3492-11d3-8F6F-0060089C05B1";
constexpr char kLauncherEventName[] = "D6E7FC97-64F9-4d28-B52C-754EDF721C6F";
#ifdef RA2_NATIVE_YR
constexpr char kLauncherExpectedMessage[] = "UIDATA,3DDATA,MAPS";
#else
constexpr char kLauncherExpectedMessage[] = "(c) 2000 Electronic Arts, Inc. All Rights Reserved";
#endif
extern "C" void *CreateMutexA(void *security, int owned, const char *name);
extern "C" void *CreateEventA(void *security, int manual, int initial, const char *name);
// C linkage, as the original's entry and the draft declare it.
extern "C" int WinMain(HINSTANCE__ *instance, HINSTANCE__ *previous, char *command_line, int show);
extern "C" void ra2port_set_play_mode(int width, int height);   // port/src/ddraw_dsound.cpp (lane Y11)
// The data the original stores, read from the installed game.exe at run time
// (native/data/original_data.cpp, port/src/original_image.cpp).
struct ra2_original_global;
struct ra2_original_place;
extern "C" const ra2_original_global ra2_original_globals[];
extern "C" const ra2_original_place ra2_original_storage[];
namespace ra2port { int load_original_data(const ra2_original_global *table, const ra2_original_place *places); }
// Records with layouts original_data.py leaves out, filled after it (link/behaviour_m23.cpp).
void ra2_native_original_records();
#endif
void ra2_install_sdl_host();
#ifdef RA2_NATIVE_GAME
void ra2_sdl_host_options(bool app, bool fullscreen, void (*on_quit)());
bool ra2_sdl_host_fullscreen();
void ra2_sdl_host_use_window(SDL_Window *window);
void ra2_sdl_host_touch_options(int checkpoint_seconds);
void ra2_sdl_host_main_menu_handler(void (*idle)());
#endif
extern "C" int ra2port_initterm_last(int *units);
extern "C" void ra2port_run_to(const char *target, int seconds);
extern "C" void ra2port_run_end(const char *why);
extern "C" void ra2port_run_retire(void);
extern "C" int ra2port_stop_threads(void);   // port/src/run_progress.cpp (lane Y9)
extern "C" void ra2port_set_skirmish(const char *map, int frames);
extern "C" void ra2port_set_skirmish_order(const char *order);
extern "C" void ra2port_set_frames(int frames);
#include <stdlib.h>
#include <sys/stat.h>
#include <string.h>
#include <unistd.h>
// The app mode needs the game (host.cpp is linked with it only). Its platform
// services come from host_os.hpp (Scout1247).
#if defined(RA2_NATIVE_GAME)
#define RA2_APP_MODE 1
#include "app_mode.hpp"
#endif

#ifdef RA2_APP_MODE
// The combined app (RA2_NATIVE_ENGINE): the game ends through its main menu's Exit Game and its engine starts again in
// the same process (the Mod settings page's restart where the app cannot relaunch: iOS); false where it cannot (not
// at the main menu, or not an engine).
bool engine_restart_same_game();
bool engine_restart_possible();     // the same: an engine (it can end and start again), wherever the menu is
namespace {
app::Settings app_settings;
SDL_Window *app_window = nullptr;     // iOS: the window made before the game (setup_imported)
// The fullscreen state is remembered for the next start, however the game ends
// (WinMain returning, the game's own exit, the host's quit fallback).
void save_app_settings()
{
    app_settings.values["fullscreen"] = ra2_sdl_host_fullscreen() ? "1" : "0";
    app_settings.save();
}
// The enhancements' settings (platform/sdl/enhancements.cpp): enh_* keys of this file,
// never RA2.INI.
std::string enhancement_get(const char *key) { return app_settings.get(key); }
// Mods (lane C16, level 2): the game folder (for the Mods folder in it), this process's arguments
// (a restart passes them on without --mod: the saved choice is used) and a restart asked for.
std::string mods_data_dir;
// Each game its own mod and map packs: a Yuri's Revenge mod is never read by Red Alert 2. Yuri's Revenge's choice
// was "mod" before (shared with Red Alert 2): migrate_yr_mod takes it over once.
#ifdef RA2_NATIVE_YR
const char *const kModKey = "mod_yr", *const kPacksKey = "mappacks_yr";
#else
const char *const kModKey = "mod", *const kPacksKey = "mappacks";
#endif
// Each mod's game mode and options (the Mod settings page; ra2port::game_modes): "mode_yr:<folder>" = the mode's
// name (absent: the mod's default), "options_yr:<folder>" = the options that differ from the defaults,
// "chkNavalCombat=true,cmbSuperweapons=2". Yuri's Revenge only (Red Alert 2 merges no game modes).
const char *const kModePrefix = "mode_yr:", *const kOptionsPrefix = "options_yr:";
std::string running_mod;                    // the folder name of the mod this process runs ("": none)
std::vector<std::string> running_packs;     // the map packs it runs with
// The running mod's saved game mode handed to the game (RA2_NATIVE_GAME_MODE / _OPTIONS still win).
void use_game_mode_setting(const std::string &folder)
{
    ra2port::set_game_mode_choice(app_settings.get((kModePrefix + folder).c_str()),
                                  app_settings.get((kOptionsPrefix + folder).c_str()));
}
// Yuri's Revenge's mod choice before it had its own key: "mod" (which Red Alert 2 keeps) read once into "mod_yr".
void migrate_yr_mod()
{
#ifdef RA2_NATIVE_YR
    if (app_settings.values.count(kModKey)) return;
    app_settings.values[kModKey] = app_settings.get("mod");
    app_settings.save();
    fprintf(stderr, "app: Yuri's Revenge's mod choice taken from \"mod\": %s\n",
            app_settings.get(kModKey).empty() ? "none" : app_settings.get(kModKey).c_str());
#endif
}
std::vector<std::string> restart_args;
bool restart_wanted = false;
void restart_if_wanted()
{
    if (!restart_wanted) return;
    restart_wanted = false;
    char self[2048];
    snprintf(self, sizeof self, "%s", app::exe_path().c_str());
    // RA2_NATIVE_NO_RELAUNCH=1 (tests): the choice is saved and the app ends, nothing started.
    if (getenv("RA2_NATIVE_NO_RELAUNCH")) {
        fprintf(stderr, "app: restarting for the mod: not started (RA2_NATIVE_NO_RELAUNCH)\n");
        fflush(stderr);
        return;
    }
    bool ok = hostos::relaunch(self, restart_args);
    fprintf(stderr, "app: restarting for the mod: %s\n", ok ? "started" : "could not start");
    fflush(stderr);
}
// The host's quit (_exit after this, no atexit handlers): the settings saved, then a restart asked for.
void save_and_restart()
{
    save_app_settings();
    restart_if_wanted();
}
// A restart for the mod chosen waits for the main menu (the in-process restart: main_menu_idle).
bool restart_pending = false;
// The Mod row's choice: saved, then the game starts again with it: the app relaunched (the Mac), or the game ended and
// started again in the same process once the main menu shows (the combined app's engines: iOS; on the Mac with
// RA2_NATIVE_TEST_ENGINE_RESTART=1, tests), else from the next start. True when the restart waits for the main menu.
bool switch_mod(const char *name)
{
    app_settings.values[kModKey] = name ? name : "";
    app_settings.save();
    bool in_process = engine_restart_possible() && (!hostos::relaunch_supported() || getenv("RA2_NATIVE_TEST_ENGINE_RESTART"));
    if (!in_process && hostos::relaunch_supported()) {
        restart_wanted = true;
        SDL_Event quit = {};
        quit.type = SDL_EVENT_QUIT;
        SDL_PushEvent(&quit);
        fprintf(stderr, "app: mod %s chosen: restarting\n", name && *name ? name : "none");
        return false;
    }
    if (in_process) {
        restart_pending = true;
        fprintf(stderr, "app: mod %s chosen: the game starts again at the main menu\n", name && *name ? name : "none");
        return true;
    }
    fprintf(stderr, "app: mod %s chosen: used at the next start\n", name && *name ? name : "none");
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_INFORMATION, "Mod",
                             "The mod or map packs you chose are used the next time you open RA2.", app_window);
    return false;
}
void enhancement_set(const char *key, const char *value)
{
    app_settings.values[key] = value;
    app_settings.save();
}
}
#endif
#if defined(RA2_APP_MODE) && !defined(RA2_NATIVE_ENGINE)
bool engine_restart_same_game() { return false; }   // a whole app: it relaunches instead (or not at all)
bool engine_restart_possible() { return false; }
#endif
#ifdef RA2_NATIVE_GAME
#include <string>
extern "C" int ra2_enh_sidebar_height(int screen_height);   // platform/sdl/enhancements.cpp
void ra2_enhancements_store(std::string (*get)(const char *), void (*set)(const char *, const char *));

// A plain launch (not the packaged app: Linux, and a terminal start on the Mac) keeps the same
// settings file and the same Enhancements page as the app, so a choice made on the page survives a
// restart. It used to be app-only: `launched_as_app()` is false on Linux, so `app_mode` was false,
// and both `ra2_enhancements_store` and the save-on-exit call sat inside the app block -- nothing was
// written and there was no settings file at all, so Fullscreen, Scale movies and every other row was
// lost when the game quit.
// A --run-to test run writes nothing (its environment and its write folder are the test's), and
// RA2_NATIVE_SETTINGS names another file for the first-run tests, which both paths honour.
void install_settings_without_app()
{
    app_settings.load();
    ra2_enhancements_store(enhancement_get, enhancement_set);
    // The saved Fullscreen has to be applied, and the app settings saved on the way out (Scout1250,
    // the user: "fullscreen still does not remember its previous state"). Two halves were missing
    // on a plain launch. Opening the window took want_fullscreen from `ra2_sdl_host_options`, which
    // only the packaged-app path called, so the saved value was read and never used: every launch
    // started windowed. And quitting went through the host's `quit()`, which saves RA2.INI
    // (`ra2_native_save_settings`) and then calls `_exit(0)` -- that skips atexit, so the settings
    // file was not written either. `ra2_sdl_host_options` sets both the fullscreen the window opens
    // with and the on-quit save, so the same call the app makes fixes each; `app` stays false,
    // which keeps the focus pause off and leaves RA2_NATIVE_FOCUS_PAUSE to ra2_install_sdl_host.
    // The window may already be fullscreen (Alt+Return) when the game ends: save_app_settings
    // records the live state, not the toggle.
    ra2_sdl_host_options(false, app_settings.get("fullscreen") == "1", save_and_restart);
    atexit(save_app_settings);
}
#endif

#ifdef RA2_NATIVE_GAME
extern "C" int ra2_native_draw_selftest(void);   // link/selftest_draw.cpp (lane C17, tests)
extern "C" int ra2_native_vqa_selftest(void);    // link/selftest_vqa.cpp (lane C16, tests)
#endif
// The folder of a mod named on the command line (lane C16): the name as a folder, else
// Mods/<name> in the app's support folder (the app) or in the game folder, folder names in any
// case; "" when there is none.
static bool is_dir(const std::string &p)
{
    struct stat st;
    return stat(p.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}
static std::string child_any_case(const std::string &dir, const std::string &name)
{
    if (is_dir(dir + "/" + name)) return dir + "/" + name;
    if (DIR *d = opendir(dir.c_str())) {
        while (struct dirent *e = readdir(d)) {
            if (!strcasecmp(e->d_name, name.c_str()) && is_dir(dir + "/" + e->d_name)) {
                std::string found = dir + "/" + e->d_name;
                closedir(d);
                return found;
            }
        }
        closedir(d);
    }
    return std::string();
}
// The mods to choose from (lane C16, level 2: the Enhancements row "Mod"): the folders in Mods in
// the app's support folder and in the game folder, by name (the first spelling of a name), sorted.
static std::vector<std::string> mods_in(const std::vector<std::string> &roots, const char *kind = "Mods")
{
    std::vector<std::string> names;
    for (const std::string &root : roots) {
        std::string mods = child_any_case(root, kind);
        DIR *d = mods.empty() ? nullptr : opendir(mods.c_str());
        if (!d) continue;
        while (struct dirent *e = readdir(d)) {
            if (e->d_name[0] == '.' || !is_dir(mods + "/" + e->d_name)) continue;
            bool listed = false;
            for (const std::string &n : names) listed = listed || !strcasecmp(n.c_str(), e->d_name);
            if (!listed) names.push_back(e->d_name);
        }
        closedir(d);
    }
    std::sort(names.begin(), names.end(), [](const std::string &a, const std::string &b) { return strcasecmp(a.c_str(), b.c_str()) < 0; });
    return names;
}
// The folders holding a Mods folder (lane C16, level 3): the app's support folder and, on iOS, its
// Documents (the Files app shows Documents/Mods), then the game folder.
static std::vector<std::string> mod_roots(const char *data)
{
    std::vector<std::string> roots;
#ifdef RA2_APP_MODE
    roots.push_back(app::support_dir());
    if (hostos::imports_game_files()) {
        std::string writes = app::game_write_dir();
        size_t slash = writes.find_last_of('/');
        if (slash != std::string::npos) roots.push_back(writes.substr(0, slash));
    }
#endif
    if (data) roots.push_back(data);
    return roots;
}
static std::string find_mod(const char *mod, const char *data, const char *kind = "Mods")
{
    std::string m = mod;
    if (m.find('/') != std::string::npos || m.find('\\') != std::string::npos) return is_dir(m) ? m : std::string();
    std::vector<std::string> roots = mod_roots(data);
    for (const std::string &root : roots) {
        std::string mods = child_any_case(root, kind);
        if (mods.empty()) continue;
        std::string found = child_any_case(mods, m);
        if (!found.empty()) return found;
    }
    return std::string();
}

// Missing Ares is a compatibility warning, not a launch gate. Ares-derived code is absent from this build, so some
// parts of such a mod may fail, but loading its permitted files lets users test the behavior we do support.
static bool mod_needs_ares(const std::string &found)
{
#ifdef RA2_NATIVE_YR
    return !found.empty() && mods::needs_ares(found);
#else
    (void)found;
    return false;
#endif
}
// A mod's folder read ahead of the installation, with its mod.ini's file renames, archive choices and start-up.
static void use_mod(const std::string &found)
{
    ra2port::set_mod_dir(found.c_str());
    ra2port::set_mod_renames(mods::renames(found));
    ra2port::set_mod_sources(mods::sources(found));
    ra2port::set_mod_skip_startup(mods::skips_startup(found));
    if (!found.empty() && !ra2port::ext_configured() && !std::getenv("RA2_NATIVE_EXTENSIONS")) {
        ra2port::ext_configure(true, false);
    }
}
// "a|b|c" into its names.
static std::vector<std::string> split_bars(const std::string &list)
{
    std::vector<std::string> out;
    for (size_t at = 0; at <= list.size();) {
        size_t bar = list.find('|', at);
        std::string name = list.substr(at, bar == std::string::npos ? std::string::npos : bar - at);
        at = bar == std::string::npos ? list.size() + 1 : bar + 1;
        if (!name.empty()) out.push_back(name);
    }
    return out;
}
static bool map_file_name(const char *name)
{
    const char *dot = strrchr(name, '.');
    return dot && (!strcasecmp(dot, ".mmx") || !strcasecmp(dot, ".yro") || !strcasecmp(dot, ".mpr") ||
                   !strcasecmp(dot, ".yrm") || !strcasecmp(dot, ".map"));
}
static int map_files_in(const std::string &dir)
{
    int n = 0;
    if (DIR *d = opendir(dir.c_str())) {
        while (struct dirent *e = readdir(d)) if (map_file_name(e->d_name)) ++n;
        closedir(d);
    }
    return n;
}

#ifdef RA2_APP_MODE
namespace {
// The Mod settings page (platform/sdl/mod_settings.hpp): the mods and map packs found, the choice saved.
// A mod's game modes and options, with the choice saved for it (else the defaults).
void mod_game_modes(modsettings::Mod &e, const std::string &found)
{
    ra2port::GameModesInfo info = ra2port::game_modes(found);
    if (info.modes.empty()) return;
    for (const ra2port::GameModeInfo &gm : info.modes) e.modes.push_back({gm.name, gm.label, gm.forced});
    std::string saved = app_settings.get((kModePrefix + e.folder).c_str());
    e.mode = e.modes[0].name;
    for (const modsettings::Mode &gm : e.modes)
        if (!strcasecmp(gm.name.c_str(), saved.c_str())) e.mode = gm.name;
    std::string chosen = app_settings.get((kOptionsPrefix + e.folder).c_str());
    for (const ra2port::GameOptionInfo &o : info.options) {
        modsettings::Option opt;
        opt.name = o.name;
        opt.label = o.label;
        opt.tooltip = o.tooltip;
        opt.checkbox = o.checkbox;
        opt.items = o.items;
        opt.def = o.def;
        e.options.push_back(opt);
        std::string value = o.def;
        std::string items = chosen;      // name=value,... (any case for the name)
        for (char &c : items) if (c == ',') c = '|';
        for (const std::string &item : split_bars(items)) {
            size_t eq = item.find('=');
            if (eq != std::string::npos && !strcasecmp(item.substr(0, eq).c_str(), o.name.c_str())) value = item.substr(eq + 1);
        }
        if (o.checkbox) value = (value == "true" || value == "1" || value == "yes" || value == "True") ? "true" : "false";
        e.option_values.push_back(value);
    }
}
modsettings::Lists mods_load()
{
    const char *data = mods_data_dir.empty() ? nullptr : mods_data_dir.c_str();
    std::vector<std::string> roots = mod_roots(data);
    // An archive put in a Mods or MapPacks folder while the game runs (the Files app on iOS) is unpacked when the page
    // reads the lists, as at start.
    for (const std::string &root : roots)
        for (const char *kind : {"Mods", "MapPacks"}) {
            std::string dir = child_any_case(root, kind);
            if (!dir.empty()) mods::import_zips(dir);
        }
    modsettings::Lists lists;
    for (const std::string &name : mods_in(roots, "Mods")) {
        modsettings::Mod e;
        e.folder = name;
        std::string found = find_mod(name.c_str(), data, "Mods");
        // Only this game's mods (and those whose game isn't known): a Yuri's Revenge mod in Red Alert 2's list, or
        // the other way, can't run. The mod chosen is listed anyway, so it can be changed.
#ifdef RA2_NATIVE_YR
        const char other = 'r';
#else
        const char other = 'y';
#endif
        if (!found.empty() && mods::game(found) == other && strcasecmp(name.c_str(), app_settings.get(kModKey).c_str()) != 0) {
            fprintf(stderr, "mods: %s not listed (a %s mod)\n", name.c_str(), other == 'y' ? "Yuri's Revenge" : "Red Alert 2");
            continue;
        }
        e.needs_ares = mod_needs_ares(found);
        if (e.needs_ares) ++lists.ares_missing;
        if (!found.empty()) {
            mods::manifest(found, &e.title, &e.description);
#ifdef RA2_NATIVE_YR
            mod_game_modes(e, found);
#endif
        }
        lists.mods.push_back(e);
    }
    for (const std::string &name : mods_in(roots, "MapPacks")) {
        modsettings::Pack e;
        e.folder = name;
        std::string found = find_mod(name.c_str(), data, "MapPacks");
        if (!found.empty()) {
            mods::gather_map_pack(found);
            mods::manifest(found, &e.title, &e.description);
            if (e.description.empty()) {
                int n = map_files_in(found);
                e.description = n == 1 ? "1 map." : std::to_string(n) + " maps.";
            }
        }
        lists.packs.push_back(e);
    }
    lists.packs_on = split_bars(app_settings.get(kPacksKey));
    return lists;
}
// A mod's game mode and option values saved (the default mode and default options are not written), and used from
// the next game when it is the mod running.
void save_game_mode(const modsettings::Mod &m)
{
    if (m.modes.empty()) return;
    std::string mode = strcasecmp(m.mode.c_str(), m.modes[0].name.c_str()) ? m.mode : std::string();
    std::string list;
    for (size_t i = 0; i < m.options.size() && i < m.option_values.size(); ++i)
        if (!m.option_values[i].empty() && m.option_values[i] != m.options[i].def) list += (list.empty() ? "" : ",") + m.options[i].name + "=" + m.option_values[i];
    auto put = [](const std::string &key, const std::string &v) {
        if (v.empty()) app_settings.values.erase(key);
        else app_settings.values[key] = v;
    };
    std::string was_mode = app_settings.get((kModePrefix + m.folder).c_str()), was_list = app_settings.get((kOptionsPrefix + m.folder).c_str());
    put(kModePrefix + m.folder, mode);
    put(kOptionsPrefix + m.folder, list);
    if (was_mode != mode || was_list != list)
        fprintf(stderr, "app: game mode for %s: %s%s%s\n", m.folder.c_str(), mode.empty() ? m.modes[0].name.c_str() : mode.c_str(),
                list.empty() ? "" : ", options ", list.c_str());
    if (m.folder == running_mod) use_game_mode_setting(m.folder);
}
// Ok on the Enhancements page: each mod's game mode saved, the map packs and the mod; the game starts again when the
// mod or the packs differ from what runs. True when that restart waits for the main menu (the in-process restart).
bool mods_apply(const std::string &mod, const std::vector<std::string> &packs, const std::vector<modsettings::Mod> &edited)
{
    for (const modsettings::Mod &m : edited) save_game_mode(m);
    std::string list;
    for (const std::string &p : packs) list += (list.empty() ? "" : "|") + p;
    std::vector<std::string> now = packs, was = running_packs;
    std::sort(now.begin(), now.end());
    std::sort(was.begin(), was.end());
    bool packs_changed = now != was;
    if (packs_changed) fprintf(stderr, "app: map packs: %s\n", list.empty() ? "none" : list.c_str());
    app_settings.values[kPacksKey] = list;
    app_settings.save();
    if (mod == running_mod && !packs_changed) return false;
    fprintf(stderr, "enhancements: mod %s chosen (running %s)%s\n", mod.empty() ? "none" : mod.c_str(),
            running_mod.empty() ? "none" : running_mod.c_str(), packs_changed ? ", map packs changed" : "");
    return switch_mod(mod.c_str());     // saves it, then starts the game again (or says when it applies)
}

// Add (the Mod settings page): a folder, or a .zip or .rar unpacked, copied into the app's Mods folder, or MapPacks when it holds maps
// and no game files (or as a test asks). Mac and Windows: the system's open dialog (SDL's, as the first run's game folder); iOS: the
// Files picker (a folder, a .zip or a .rar).
void count_kinds(const std::string &dir, int depth, int *maps, int *game_files)
{
    if (depth > 4) return;
    DIR *d = opendir(dir.c_str());
    if (!d) return;
    while (struct dirent *e = readdir(d)) {
        if (e->d_name[0] == '.') continue;
        std::string p = dir + "/" + e->d_name;
        if (is_dir(p)) { count_kinds(p, depth + 1, maps, game_files); continue; }
        const char *dot = strrchr(e->d_name, '.');
        if (map_file_name(e->d_name)) ++*maps;
        else if (!strcasecmp(e->d_name, "mod.ini") ||
                 (dot && (!strcasecmp(dot, ".mix") || !strcasecmp(dot, ".csf") || !strcasecmp(dot, ".shp") ||
                          !strcasecmp(dot, ".vxl") || !strcasecmp(dot, ".pal") || !strcasecmp(dot, ".bik") ||
                          !strcasecmp(dot, ".dll"))))
            ++*game_files;
    }
    closedir(d);
}
bool copy_tree(const std::string &from, const std::string &to)
{
    app::make_dirs(to);
    DIR *d = opendir(from.c_str());
    if (!d) return false;
    bool ok = true;
    while (struct dirent *e = readdir(d)) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        std::string a = from + "/" + e->d_name, b = to + "/" + e->d_name;
        struct stat st;
#ifdef _WIN32
        if (stat(a.c_str(), &st) != 0) continue;
#else
        if (lstat(a.c_str(), &st) != 0) continue;
#endif
        if (S_ISDIR(st.st_mode)) ok = copy_tree(a, b) && ok;
        else if (S_ISREG(st.st_mode)) ok = gamefiles::copy_file(a, b) && ok;     // links and others: not a mod's
    }
    closedir(d);
    return ok;
}
// Moves a staged folder into Mods or MapPacks (kind; null: by what it holds) under a free name.
void place_added(const std::string &staged, std::string name, const char *kind)
{
    int maps = 0, game_files = 0;
    count_kinds(staged, 0, &maps, &game_files);
    bool pack = kind ? !strcmp(kind, "MapPacks") : maps > 0 && game_files == 0;
    bool needs_ares = !pack && mods::needs_ares(staged);
    std::string dir = mod_roots(nullptr).back() + (pack ? "/MapPacks" : "/Mods");
    app::make_dirs(dir);
    std::string to = dir + "/" + name;
    for (int n = 2; is_dir(to); ++n) to = dir + "/" + name + " " + std::to_string(n);
    if (rename(staged.c_str(), to.c_str()) != 0) {
        fprintf(stderr, "mods: %s could not be moved into %s\n", staged.c_str(), dir.c_str());
        gamefiles::remove_tree(staged);
        return;
    }
    if (pack) mods::gather_map_pack(to);
    fprintf(stderr, "mods: added %s %s (%d map files, %d game files)\n", pack ? "map pack" : "mod", to.c_str(), maps, game_files);
    if (needs_ares) {
        fprintf(stderr, "mods: %s needs Ares; added for partial-compatibility testing\n", name.c_str());
        ra2_enhancements_mods_notice(name + " needs Ares. Added for testing; Ares-dependent behavior may fail.");
    } else {
        ra2_enhancements_mods_notice("");
    }
    ra2_enhancements_mods_changed();
}
// A folder or archive put into Mods or MapPacks (kind; null: by what it holds): Add once a path is picked, and tests
// (modsettings::Host::add_path, RA2_NATIVE_TEST_MODS_IMPORT).
void add_path(const std::string &picked, const char *kind)
{
    std::string path = picked;
    if (path.empty()) return;
    while (path.size() > 1 && path.back() == '/') path.pop_back();
    std::string base = path.substr(path.find_last_of('/') + 1);
    std::string staging = mod_roots(nullptr).back() + "/.adding";
    gamefiles::remove_tree(staging);
    app::make_dirs(staging);
    size_t len = base.size();
    if (len > 4 && (!strcasecmp(base.c_str() + len - 4, ".zip") || !strcasecmp(base.c_str() + len - 4, ".rar"))) {
        std::string name = base.substr(0, len - 4);
        if (!gamefiles::copy_file(path, staging + "/" + base) || mods::import_zips(staging) != 1) {
            fprintf(stderr, "mods: %s could not be added (not an archive this app can unpack)\n", path.c_str());
            gamefiles::remove_tree(staging);
            return;
        }
        place_added(staging + "/" + name, name, kind);
    } else if (is_dir(path)) {
        if (!copy_tree(path, staging + "/" + base)) {
            fprintf(stderr, "mods: %s could not be copied\n", path.c_str());
            gamefiles::remove_tree(staging);
            return;
        }
        place_added(staging + "/" + base, base, kind);
    } else {
        fprintf(stderr, "mods: %s is neither a folder nor a .zip or .rar\n", path.c_str());
    }
    gamefiles::remove_tree(staging);
}
void add_picked(std::string path) { add_path(path, nullptr); }
void add_picked_cb(void *, const char *path) { add_picked(path ? path : ""); }
void mods_add(int which)
{
    if (hostos::imports_game_files()) {
        void *native = app_window ? SDL_GetPointerProperty(SDL_GetWindowProperties(app_window), SDL_PROP_WINDOW_UIKIT_WINDOW_POINTER, nullptr) : nullptr;
#ifdef __ANDROID__
        native = app_window;     // host_android.cpp pick_mod_source: the activity's archive picker (lane A1)
#endif
        if (!native || !hostos::pick_mod_source(native, add_picked_cb, nullptr)) fprintf(stderr, "mods: no picker\n");
        return;
    }
    if (which == 0) {
        add_picked(app::pick_folder(std::string()));
    } else {
        app::Pick p;
        static const SDL_DialogFileFilter filters[] = {{"Mods and map packs (.zip, .rar)", "zip;rar"}};
        std::string answer;
        if (app::scripted_answer(answer)) p.path = answer, p.done = true;
        else SDL_ShowOpenFileDialog(app::picked, &p, nullptr, filters, 1, nullptr, false);
        std::string path = app::wait_pick(p);
        fprintf(stderr, "app: file chosen: %s\n", path.empty() ? "(cancelled)" : path.c_str());
        add_picked(path);
    }
}
// At the main menu (host.cpp, each idle step there): a restart for the mod chosen waiting for it; and the tests'
// RA2_NATIVE_TEST_OPEN_MODS=1, which opens Options (then Enhancements, then the Mod settings page) once.
void main_menu_idle()
{
    if (restart_pending && engine_restart_same_game()) {
        restart_pending = false;
        fprintf(stderr, "app: the game starts again for the mod chosen\n");
    }
    static bool test_opened = false;
    const char *test = getenv("RA2_NATIVE_TEST_OPEN_MODS");
    if (!test_opened && test && *test == '1' && !restart_pending) {
        test_opened = true;
        fprintf(stderr, "mods: test: the main menu's Options\n");
        ra2port::press_main_menu(0x55C);     // Options (YR's and RA2's main menu)
    }
}
}
#endif

#ifdef RA2_NATIVE_ENGINE
// The combined app (lane Y5; native/yr/README.md "One game"). The thin host passes the window
// the previous engine used, whether start-up movies play (not after a swap) and the toggle's
// label; the main menu's toggle ends this game through its own Exit Game (the port presses it
// and the question's OK, ra2port::request_game_exit) and the host learns it from swap.
void ra2_sdl_host_release();        // host.cpp: renderer, audio stream and event watch gone
void *ra2_sdl_host_window();        // host.cpp: the window the game used (left open)
void ra2_sdl_host_freeze(bool on);  // host.cpp: presents ignored (the last menu frame stays)
namespace {
ra2_engine_host *engine = nullptr;
void engine_toggle_clicked()
{
    fprintf(stderr, "engine: game toggle: ending this game for %s\n", engine->toggle_label);
    fflush(stderr);
    engine->swap = 1;
    ra2_sdl_host_freeze(true);
    ra2port::request_game_exit();
}
}
#ifdef RA2_APP_MODE
bool engine_restart_possible() { return engine != nullptr; }
// The Mod settings page's restart (iOS): this game ends through its main menu's Exit Game, as the toggle ends it, and
// the thin host starts the same game again (swap 2), which reads the mod and map packs saved.
bool engine_restart_same_game()
{
    if (!engine || !ra2port::main_menu_shown()) return false;
    fprintf(stderr, "engine: restart: ending this game to start it again\n");
    fflush(stderr);
    engine->swap = 2;
    ra2_sdl_host_freeze(true);
    ra2port::request_game_exit();
    return true;
}
#endif
static int host_main(int argc, char **argv);
#ifdef _WIN32
#define RA2_ENGINE_EXPORT __declspec(dllexport)   // the engine DLL's one export (lane Y16)
#else
#define RA2_ENGINE_EXPORT __attribute__((visibility("default")))
#endif
extern "C" RA2_ENGINE_EXPORT int ra2_engine_main(int argc, char **argv, ra2_engine_host *host)
{
    if (!host || host->version != RA2_ENGINE_API_VERSION) return 70;
#ifdef RA2_NATIVE_YR
    if (host->game != RA2_ENGINE_YR) return 70;
#else
    if (host->game != RA2_ENGINE_RA2) return 70;
#endif
    engine = host;
    engine->swap = 0;
    if (engine->window) ra2_sdl_host_use_window((SDL_Window *)engine->window);
    if (engine->toggle_label && *engine->toggle_label) ra2port::set_game_toggle(engine->toggle_label, engine_toggle_clicked);
    if (engine->skip_intro) ra2port::set_skip_startup_movies(true);
    int code = host_main(argc, argv);
    // Lane Y9: the host ends the game's remaining threads after its exit handlers (a
    // one-executable engine's code stays live and its data is reset at its next start).
    engine->stop_threads = ra2port_stop_threads;
    engine->window = ra2_sdl_host_window();
    ra2_sdl_host_release();
    return code;
}
static int host_main(int argc, char **argv)
#else
int main(int argc, char **argv)
#endif
{
#ifdef RA2_NATIVE_GAME
    if (getenv("RA2_NATIVE_DRAW_SELFTEST")) return ra2_native_draw_selftest();
    if (getenv("RA2_NATIVE_VQA_SELFTEST")) return ra2_native_vqa_selftest();
#endif
#ifdef RA2_APP_MODE
    // The crash dialog of RA2.app (app_mode.hpp): a fresh process.
    if (argc == 3 && !strcmp(argv[1], "--crash-report")) return app::crash_report(argv[2]);
#endif
    const char *data = getenv("RA2_DATA_DIR");
    bool smoke = false;
    // Test runs (README "Start-up test runs"): --run-to=<milestone> starts the
    // game, logs each start-up milestone and ends by itself at that milestone,
    // the first unrecovered function, a fault or --run-seconds (default 5).
    // The installation is never written: writes go to --write-dir (default a
    // fresh directory under $TMPDIR). Dialogs and message boxes are never shown.
    const char *run_to = nullptr;
    const char *write_dir = nullptr;
    int run_seconds = 5;
    // Skirmish harness (README "Skirmish harness"): Main_Game starts a skirmish
    // on <map> without the menu dialogs and runs N Main_Loop frames.
    const char *skirmish = nullptr;
    int skirmish_frames = 1;
    // The game's own command line (WinMain's lpCmdLine, e.g. "-noaudio").
    const char *game_args = "";
    // The native game skips the CD check (user decision 2026-11-08): unless the
    // game's command line names a CD path itself (-CD<path>) or --cd-check asks
    // for the original check, it gets Parse_Command_Line's -CD. (every file is
    // read from the installation; CD::Force_Available and Get_CD_Index pass).
    bool cd_check = false;
    // --play=<map>: an interactive skirmish on <map> (as --skirmish names it).
    const char *play = nullptr;
    // Mac app mode (README "Mac app"): RA2.app launched from Finder, or --app.
    // First-run setup, the settings, the log file and the crash dialog.
    bool app_flag = false, setup_flag = false;
    const char *mod = getenv("RA2_NATIVE_MOD");
    for (int i = 1; i < argc; ++i) {
        if (!strcmp(argv[i], "--data-dir") && i + 1 < argc) data = argv[++i];
        else if (!strcmp(argv[i], "--smoke-test")) smoke = true;
        else if (!strncmp(argv[i], "--run-to=", 9)) run_to = argv[i] + 9;
        else if (!strncmp(argv[i], "--run-seconds=", 14)) run_seconds = atoi(argv[i] + 14);
        else if (!strncmp(argv[i], "--write-dir=", 12)) write_dir = argv[i] + 12;
        else if (!strncmp(argv[i], "--skirmish=", 11)) skirmish = argv[i] + 11;
        else if (!strncmp(argv[i], "--game-args=", 12)) game_args = argv[i] + 12;
        else if (!strncmp(argv[i], "--skirmish-frames=", 18)) skirmish_frames = atoi(argv[i] + 18);
        else if (!strncmp(argv[i], "--skirmish-order=", 17)) ra2port_set_skirmish_order(argv[i] + 17);
        else if (!strcmp(argv[i], "--cd-check")) cd_check = true;
        else if (!strncmp(argv[i], "--play=", 7)) play = argv[i] + 7;
        else if (!strncmp(argv[i], "--frames=", 9)) ra2port_set_frames(atoi(argv[i] + 9));
        else if (!strncmp(argv[i], "--input-script=", 15)) setenv("RA2_NATIVE_INPUT_SCRIPT", argv[i] + 15, 1);
        else if (!strcmp(argv[i], "--app")) app_flag = true;
        else if (!strcmp(argv[i], "--setup")) setup_flag = true;
        // --load-save=<file> (lane C15, a test run's): the menus go to Load Saved Game and
        // load <file> as Resume at start does (ra2port::request_resume); with
        // --run-to=frames --frames=N the run ends N Main_Loop frames into the loaded game.
        else if (!strncmp(argv[i], "--load-save=", 12)) ra2port::request_resume(argv[i] + 12);
        // --mod=<name or folder> (lane C16, mod support level 1; RA2_NATIVE_MOD the same): the
        // mod's folder is read ahead of the installation (ra2port::set_mod_dir).
        else if (!strncmp(argv[i], "--mod=", 6)) mod = argv[i] + 6;
#ifdef RA2_APP_MODE
        // --after-pid=<pid> (lane C16, mods level 2): a restart for a new mod waits for the app
        // that started it to end (hostos::relaunch).
        else if (!strncmp(argv[i], "--after-pid=", 12)) hostos::wait_for_process(atol(argv[i] + 12));
        if (strncmp(argv[i], "--mod=", 6) && strncmp(argv[i], "--after-pid=", 12)) restart_args.push_back(argv[i]);
#endif
    }
#ifdef RA2_APP_MODE
    bool app_mode = app_flag || (app::in_bundle() && !run_to && !skirmish && !smoke);
    if (app_mode && (run_to || skirmish || smoke)) { fprintf(stderr, "--app is the interactive game: not with --run-to, --skirmish or --smoke-test\n"); return 64; }
    if (app_mode) {
        app::install_crash_handler();
        bool log_open = getenv("RA2_NATIVE_LOG_OPENED") != nullptr;    // after a swap: the process's log is already open
        if (!getenv("RA2_NATIVE_LOG_STDERR") && !log_open) {
            fprintf(stderr, "app: logging to %s/ra2-native.log\n", app::log_dir().c_str());
            app::open_log();
        } else if (log_open && !getenv("RA2_NATIVE_LOG_STDERR")) {
            app::adopt_log();
        }
        SDL_SetAppMetadata("RA2", nullptr, "io.github.ra2native.RA2");   // the app's name (lane P98)
        // Control-click stays a left click with Control held: RA2's force fire is Ctrl+click
        // (Alt+click force move, Shift+click add to selection).
        // The macOS Control-click-is-right-click emulation turned force fire into a right click,
        // which deselects (Scout1209 r13); a trackpad's right click is the two-finger click.
    }
#else
    bool app_mode = false;
    (void)app_flag;
    (void)setup_flag;
#endif
    if (skirmish && !run_to) { fprintf(stderr, "--skirmish is a test harness: use it with --run-to=<milestone> (e.g. frame)\n"); return 64; }
    if (play && (skirmish || run_to)) { fprintf(stderr, "--play is interactive: not with --skirmish or --run-to\n"); return 64; }
    if (skirmish) ra2port_set_skirmish(skirmish, skirmish_frames);
    // Interactive skirmish (README "Playing"): the harness's start (no menu
    // dialogs yet), no frame limit, no scripted orders; the player's mouse
    // and keyboard drive the game until it is closed.
    if (play) ra2port_set_skirmish(play, 0);
    static char write_template[1024];
    if (run_to && !write_dir) {
        const char *tmp = getenv("TMPDIR");
        snprintf(write_template, sizeof write_template, "%s/ra2-native-run-XXXXXX", tmp && *tmp ? tmp : "/tmp");
        write_dir = mkdtemp(write_template);
    }
    if (write_dir) {
        mkdir(write_dir, 0755);     // a named --write-dir may not exist yet (writes below it create their parents)
        ra2port::set_write_dir(write_dir);
        fprintf(stderr, "run-to: writes go to %s\n", write_dir);
    }
    if (run_to) {
        if (smoke) { fprintf(stderr, "--run-to and --smoke-test exclude each other\n"); return 64; }
        if (!data) { fprintf(stderr, "--run-to needs --data-dir or RA2_DATA_DIR (the game installation, read only)\n"); return 64; }
        setenv("RA2_PORT_QUIET", "1", 0);
        // Test runs play into SDL's dummy device (consumed in real time, silent)
        // unless SDL_AUDIO_DRIVER names one.
        setenv("SDL_AUDIO_DRIVER", "dummy", 0);
        ra2port_run_to(run_to, run_seconds);
    }
#ifdef __ANDROID__
    // Landscape only (lane A3): without the hint SDL picks the orientation from the window's size, and a start behind
    // the lock screen (an upright window) locked the app upright, over the manifest's landscape.
    SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight");
#endif
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS)) {
        fprintf(stderr, "SDL_Init: %s\n", SDL_GetError());
        return 1;
    }
#ifdef RA2_APP_MODE
    if (app_mode) {
        // The installation and the supported game.exe: saved, or asked for.
        app_settings.load();
        {
            // This installation's random id (lane C20; win32_port.hpp set_install_id): made once
            // and kept in the settings file, never in the game's folder (Documents/Game moves
            // between devices with the saves).
            std::string id = app_settings.get("install_id");
            unsigned long value = id.empty() ? 0 : strtoul(id.c_str(), nullptr, 16);
            if (!value) {
                std::random_device random;
                while (!value) value = (unsigned long)(uint32_t)random();
                char text[16];
                snprintf(text, sizeof text, "%08lx", value);
                app_settings.values["install_id"] = text;
                app_settings.save();
            }
            ra2port::set_install_id((uint32_t)value);
        }
        std::string folder, exe;
        bool force = setup_flag || (getenv("RA2_NATIVE_SETUP") && *getenv("RA2_NATIVE_SETUP") == '1');
        if (data && !force) app_settings.values["data_dir"] = data;    // --data-dir / RA2_DATA_DIR win
        bool ready;
        if (hostos::imports_game_files()) {
            // iOS (Scout1247): the game's window first (the picker and the messages are shown
            // over it); the game's CreateWindowExA takes it over.
            SDL_Window *window = nullptr;
#ifdef RA2_NATIVE_ENGINE
            // After a swap (lane Y9): the window the previous engine used, not a second one.
            window = (SDL_Window *)engine->window;
#endif
            if (!window) window = SDL_CreateWindow(app::title(), 800, 600, SDL_WINDOW_FULLSCREEN | SDL_WINDOW_HIGH_PIXEL_DENSITY);
            app_window = window;
            if (!window) fprintf(stderr, "app: window: %s\n", SDL_GetError());
            ra2_sdl_host_use_window(window);
            void *native = window ? SDL_GetPointerProperty(SDL_GetWindowProperties(window), SDL_PROP_WINDOW_UIKIT_WINDOW_POINTER, nullptr) : nullptr;
            ready = app::setup_imported(native, force, folder, exe);
        } else {
            ready = app::setup(app_settings, force, folder, exe);
        }
        if (!ready) {
#ifdef RA2_NATIVE_ENGINE
            // The one-game app (lane Y9): the player declined this game's import (Not Now) while
            // the other game's files are in place: back to the other game's main menu, not out of
            // the app.
            if (app::other_game_ready()) {
                fprintf(stderr, "app: setup cancelled: back to the other game\n");
                engine->swap = 1;
                return 0;
            }
            fprintf(stderr, "app: setup cancelled\n");
            return 0;       // (the thin host ends SDL)
#else
            fprintf(stderr, "app: setup cancelled\n");
            SDL_Quit();
            return 0;
#endif
        }
        static std::string data_dir_kept;
        data_dir_kept = folder;
        data = data_dir_kept.c_str();
        setenv(ra2build::exe_env(app::kHostGame), exe.c_str(), 1);
        fprintf(stderr, "app: game folder %s, game.exe %s\n", folder.c_str(), exe.c_str());
        // Mods (lane C16, level 2): without --mod or RA2_NATIVE_MOD, the one chosen on the
        // Enhancements page (the settings' "mod"); its saves and RA2.INI have their own folder.
        mods_data_dir = folder;
        // Level 3 (lane C16): on iOS the Files app's Documents/Mods and Documents/MapPacks are made, and a .zip put
        // in a Mods or MapPacks folder is unpacked into a folder of its name.
        if (hostos::imports_game_files()) {
            app::make_dirs(mod_roots(nullptr).back() + "/Mods");
            app::make_dirs(mod_roots(nullptr).back() + "/MapPacks");
        }
        for (const std::string &root : mod_roots(data))
            for (const char *kind : {"Mods", "MapPacks"}) {
                std::string dir = child_any_case(root, kind);
                if (!dir.empty()) mods::import_zips(dir);
            }
        migrate_yr_mod();
        // Map packs (Options > Enhancements > Mod settings): the packs turned on ("|" between names), each
        // MapPacks/<name> in the app's folders or the game folder, read after the mod and ahead of the installation.
        // (Each start sets these afresh: the combined app's in-process restart runs this again.)
        running_packs.clear();
        running_mod.clear();
        {
            std::vector<std::string> packs;
            for (const std::string &name : split_bars(app_settings.get(kPacksKey))) {
                std::string found = find_mod(name.c_str(), data, "MapPacks");
                if (found.empty()) {
                    fprintf(stderr, "map pack: %s not found; left out\n", name.c_str());
                    continue;
                }
                mods::gather_map_pack(found);
                packs.push_back(found);
                running_packs.push_back(name);
                fprintf(stderr, "map pack: %s from %s\n", name.c_str(), found.c_str());
            }
            ra2port::set_pack_dirs(packs);
        }
        static std::string saved_mod, mod_found, mod_name;
        mod_name.clear();
        if (!mod || !*mod) {
            saved_mod = app_settings.get(kModKey);
            mod = saved_mod.c_str();
        }
        if (mod && *mod) {
            mod_found = find_mod(mod, data);
            // Keep Ares-dependent mods selected so users can test the portions supported by this build.
            if (mod_found.empty()) {
                fprintf(stderr, "mod: %s not found (a folder, or Mods/%s in the app's folder or the game folder); none used\n", mod, mod);
            } else {
                size_t slash = mod_found.find_last_of('/');
                mod_name = slash == std::string::npos ? mod_found : mod_found.substr(slash + 1);
                if (mod_needs_ares(mod_found))
                    fprintf(stderr, "mod: %s needs Ares; loading for partial-compatibility testing, Ares-dependent behavior may fail\n", mod_name.c_str());
                use_mod(mod_found);
                fprintf(stderr, "mod: %s from %s\n", mod_name.c_str(), mod_found.c_str());
                running_mod = mod_name;
                use_game_mode_setting(mod_name);
            }
            mod = nullptr;      // resolved here
        }
        {
            modsettings::Host host;
            host.load = mods_load;
            host.running = mod_name;
            host.packs_running = running_packs;
            host.restarts = hostos::relaunch_supported() || engine_restart_possible();
#ifdef RA2_NATIVE_YR
            host.game_modes = true;
#endif
            host.apply = mods_apply;
            host.add = mods_add;
            host.add_path = add_path;
            if (hostos::imports_game_files()) {
                host.add_label[0] = "Add...";          // the Files picker: a folder, a .zip or a .rar
#ifdef __ANDROID__
                host.add_label[0] = "Add .zip/.rar...";  // the activity's archive picker (lane A1): no folders
                host.where = "Mods and MapPacks in the app's folder (Android/data/<app>/files over USB)";
#else
                host.where = "the Files app's Mods and MapPacks";
#endif
            } else {
                host.add_label[0] = "Add folder...";
#ifdef __APPLE__
                host.add_label[1] = "Add .zip/.rar..."; // unpacked with zlib and libarchive (Apple platforms)
#endif
                host.where = mod_roots(nullptr).back();
                if (const char *home = getenv("HOME"))
                    if (*home && host.where.compare(0, strlen(home), home) == 0) host.where = "~" + host.where.substr(strlen(home));
            }
            ra2_enhancements_mods(host);
        }
        ra2_sdl_host_main_menu_handler(main_menu_idle);
        atexit(restart_if_wanted);
        // Writes (RA2.INI, saved games) beside the settings, never into the installation; a
        // mod's in Mods/<name> below them.
        if (!write_dir) {
            static std::string game_writes;
            game_writes = app::game_write_dir();
#ifdef RA2_NATIVE_YR
            // Yuri's Revenge keeps its own RA2MD.INI and saves (the combined app, lane Y5: the
            // Load menus of the two games never list each other's saves).
            game_writes += "/YR";
#endif
            if (!mod_name.empty()) game_writes += "/Mods/" + mod_name;
            app::make_dirs(game_writes);
            ra2port::set_write_dir(game_writes.c_str());
            fprintf(stderr, "app: writes go to %s\n", game_writes.c_str());
        }
        ra2_sdl_host_options(true, app_settings.get("fullscreen") == "1", save_and_restart);
        ra2_enhancements_store(enhancement_get, enhancement_set);
        atexit(save_app_settings);
        if (hostos::imports_game_files() && app_window) {
            // The touch app (Scout1248): the in-game resolution from the screen's size
            // (720 lines on a large screen, 600 on a phone-sized one: lane C14); checkpoints in the background and every 3 minutes. (The toolbar's
            // interface scale, "ui_scale", is gone (lane C10): Game interface size on the
            // Enhancements page sizes the interface; a scale saved before is not applied.)
            for (int i = 0; i < 10; ++i) SDL_PumpEvents();     // the safe area settles with the window
            void *native = SDL_GetPointerProperty(SDL_GetWindowProperties(app_window), SDL_PROP_WINDOW_UIKIT_WINDOW_POINTER, nullptr);
#ifdef __ANDROID__
            native = app_window;     // hostos::usable_rect: the window less the cut-out and rounded corners (lane A3)
            // Started behind the lock screen (lane A3, the user's Mi 9): the landscape-only activity's window is upright
            // until the phone is unlocked, and its size and cut-out (on the top edge, not a side) gave a 1416x600 game
            // letterboxed to 2162x916. The resolution waits for the landscape window.
            {
                int pw = 0, ph = 0;
                SDL_GetWindowSize(app_window, &pw, &ph);
                if (pw < ph) {
                    fprintf(stderr, "app: the window is upright (%dx%d): waiting for landscape\n", pw, ph);
                    for (int waited = 0; pw < ph && waited < 600000; waited += 50) {
                        SDL_Delay(50);
                        SDL_PumpEvents();
                        SDL_GetWindowSize(app_window, &pw, &ph);
                    }
                    for (int i = 0; i < 10; ++i) SDL_PumpEvents();
                    fprintf(stderr, "app: the window is %dx%d\n", pw, ph);
                }
            }
#endif
            hostos::Rect r;
            int ww = 0, wh = 0;
            SDL_GetWindowSize(app_window, &ww, &wh);
            if (!native || !hostos::usable_rect(native, &r)) r = hostos::Rect{0, 0, (double)ww, (double)wh};
#ifdef __ANDROID__
            // Android (lane A1): SDL's window size is in pixels; the screen-size rule is in points, which Android's
            // density-independent pixels are (the display scale is the density over 160 dpi).
            {
                float scale = SDL_GetWindowDisplayScale(app_window);
                if (scale > 0) r = hostos::Rect{r.x / scale, r.y / scale, r.w / scale, r.h / scale};
            }
#endif
            if (r.w < r.h) std::swap(r.w, r.h);     // started upright or folded: the landscape inner screen
            // Tests (Scout1274): RA2_NATIVE_USABLE_POINTS=<w>x<h> picks the resolution as if that
            // much were clear (the Duo's 944x634 on a Simulator that reports 594x432).
            if (const char *v = getenv("RA2_NATIVE_USABLE_POINTS")) {
                double fw = 0, fh = 0;
                if (sscanf(v, "%lfx%lf", &fw, &fh) == 2 && fw > 0 && fh > 0) r.w = fw, r.h = fh;
            }
            int gw = 0, gh = 0;
            bool normal_view = app_settings.get("enh_displayview") == "normalscreen";
            app::game_resolution_for_view(r.w, r.h, normal_view, gw, gh);
            // Game interface size (enhancements, C3): a sidebar column shown larger than the
            // map takes more of the width, so the game's width gives that back (never below 800).
            // The optional interface-size adjustment queries the SDL enhancement
            // store before the Android engine has created its renderer. On Android
            // that early callback is unsafe during first startup. The engine applies
            // the saved enhancement settings when its renderer is ready, so retain the
            // native display mode here and leave the sidebar layout to the engine.
#if !defined(__ANDROID__)
            {
                int sidebar = ra2_enh_sidebar_height(gh);
                if (sidebar > 0 && sidebar < gh) {
                    double ratio = (double)gh / sidebar;
                    int narrower = ((int)(gw - 168 * (ratio - 1) + 0.5)) & ~7;
                    gw = narrower < 800 ? 800 : narrower;
                }
            }
#endif
            fprintf(stderr, "app: usable %.0fx%.0f points (window %dx%d): %s screen, %s, play %dx%d\n", r.w, r.h, ww, wh,
                    app::large_screen(r.w, r.h) ? "large" : "phone-sized",
                    normal_view ? "normalscreen 4:3" : "widescreen", gw, gh);
            app::set_ini_resolution(ra2port::write_dir() ? ra2port::write_dir() : app::game_write_dir().c_str(), folder, gw, gh);
            ra2port_set_play_mode(gw, gh);   // Options lists it while a shell runs at 800x600 (YR; lane Y11)
            ra2_sdl_host_touch_options(180);
            // Resume at start (lane I): the system ended the app in the background after a
            // checkpoint (host.cpp's marker). Offer it once; Resume goes through the menus to
            // the load (ra2port::request_resume). RA2_NATIVE_RESUME_ANSWER=resume|menu
            // answers for tests.
            std::string marker = hostos::settings_dir() + "/resume.pending";
            std::string checkpoint = std::string(ra2port::write_dir() ? ra2port::write_dir() : app::game_write_dir().c_str()) + "/CHECKPT.SAV";
            FILE *found = fopen(marker.c_str(), "r");
            if (found) {
                fclose(found);
                remove(marker.c_str());
                FILE *save = fopen(checkpoint.c_str(), "rb");
                if (save) {
                    fclose(save);
                    int answer = 0;
                    if (const char *a = getenv("RA2_NATIVE_RESUME_ANSWER")) {
                        answer = !strcmp(a, "resume") ? 1 : 0;
                    } else {
                        const SDL_MessageBoxButtonData buttons[] = {
                            {SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, 0, "Main Menu"},
                            {SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT, 1, "Resume"},
                        };
                        const SDL_MessageBoxData box = {SDL_MESSAGEBOX_INFORMATION, app_window, "Resume your game?",
                            "RA2 was closed while a game was running. Resume from the checkpoint saved then?",
                            2, buttons, nullptr};
                        if (!SDL_ShowMessageBox(&box, &answer)) answer = 0;
                    }
                    fprintf(stderr, "app: resume offered: %s\n", answer == 1 ? "resume" : "main menu");
                    if (answer == 1) ra2port::request_resume("CHECKPT.SAV");
                }
            }
        }
        // The Network (LAN) button opens the LAN lobby by default (lane C17w); lan=0 in the settings
        // file turns it off, as RA2_NATIVE_LAN=0 does for a test run: a Finder-launched app has no
        // environment of its own (packaging/README.md). lan=1, the old switch, changes nothing.
        if (app_settings.get("lan") == "0" && !getenv("RA2_NATIVE_LAN")) setenv("RA2_NATIVE_LAN", "0", 1);
        // Saves are always written in the original game's format (lane C20, storage.cpp); the
        // settings file's old save_format switch (lane C17) is no longer read.
    }
#endif
    if (data) ra2port::set_data_dir(data);
    if (mod && *mod) {
        // A mod (lane C16): a folder given as it is, else Mods/<name> beside the app's settings
        // (the app) or in the installation (any case for the folder names).
        std::string found = find_mod(mod, data);
        if (found.empty()) {
            fprintf(stderr, "mod: %s not found (a folder, or Mods/%s in the app's folder or the game folder); none used\n", mod, mod);
        } else {
            if (mod_needs_ares(found))
                fprintf(stderr, "mod: %s needs Ares; loading for partial-compatibility testing, Ares-dependent behavior may fail\n", mod);
            use_mod(found);
            fprintf(stderr, "mod: %s from %s\n", mod, found.c_str());
        }
    }
    // RA2_NATIVE_MAP_PACKS=<folder>[:<folder>...] (tests; the app takes its map packs from the Mod settings page):
    // map pack folders read after the mod, in order.
    if (const char *packs = getenv("RA2_NATIVE_MAP_PACKS")) {
        std::vector<std::string> dirs;
        std::string list = packs;
        for (char &c : list) if (c == ':') c = '|';
        for (const std::string &dir : split_bars(list)) {
            dirs.push_back(dir);
            fprintf(stderr, "map pack: %s (%d map files)\n", dir.c_str(), map_files_in(dir));
        }
        if (!dirs.empty()) ra2port::set_pack_dirs(dirs);
    }
#ifdef RA2_NATIVE_GAME
    {
        // Every static initialiser has run when main is reached.
        int units = 0;
        int last = ra2port_initterm_last(&units);
        printf("initterm: main reached; %d initialiser units ran, the last starting at original entry #%d\n",
               units, last);
    }
    if (!smoke && data) {
        // Before WinMain: the globals the original stores in game.exe (file
        // names, tables, constants). The static initialisers ran before main
        // and saw them zero.
        ra2port::load_original_data(ra2_original_globals, ra2_original_storage);
        ra2_native_original_records();
    }
    if (!smoke) {
#ifdef RA2_APP_MODE
        // A test run (--run-to) keeps its own environment and its write folder and writes no settings:
        // a recorded run must neither inherit nor change a player's saved file.
        if (!app_mode && !run_to) install_settings_without_app();
#endif
        // Hand over to the game: it creates its window through CreateWindowExA
        // (the host hook opens the SDL window) and runs its own message loop.
        ra2_install_sdl_host();
        static char command_line[1024];
        bool has_cd = false;
        for (const char *p = game_args; *p; ++p) {
            if ((p == game_args || p[-1] == ' ') && p[0] == '-' && (p[1] == 'C' || p[1] == 'c') && (p[2] == 'D' || p[2] == 'd')) has_cd = true;
        }
        snprintf(command_line, sizeof command_line, "%s%s%s", game_args,
                 cd_check || has_cd ? "" : (*game_args ? " " : ""), cd_check || has_cd ? "" : "-CD.");
        // The native game is its own launcher: RA2.EXE created this mutex and
        // event before starting GAME.EXE, which checks the first (0x004918F0)
        // and signals the second (0x00491930). Same names (data/startup_winmain.cpp).
        CreateMutexA(nullptr, 0, kLauncherMutexName);
        CreateMutexA(nullptr, 0, kLauncherProcessMutexName);
        CreateEventA(nullptr, 0, 0, kLauncherEventName);
        // ...and answered the event with its message (0xBEEF), the text
        // Validate_Launcher 0x00491A10 expects (ra2port::set_launcher).
        ra2port::set_launcher(kLauncherEventName, kLauncherExpectedMessage);
        ra2port::progress("main");
        ra2port::progress("winmain");
        int code = WinMain((HINSTANCE__ *)(uintptr_t)0x400000, nullptr, command_line, 1);
#ifdef RA2_NATIVE_ENGINE
        // A swap: the run goes on in the other engine (no summary, SDL left running).
        if (engine->swap) {
            ra2port_run_retire();
            fprintf(stderr, "engine: WinMain returned %d: swapping\n", code);
            fflush(stderr);
            return code;
        }
#endif
        {
            char why[64];
            snprintf(why, sizeof why, "WinMain returned %d", code);
            ra2port_run_end(why);
        }
#ifndef RA2_NATIVE_ENGINE
        SDL_Quit();     // (an engine: the thin host ends SDL)
#endif
#if defined(__APPLE__) && TARGET_OS_IPHONE
        // iOS (Scout1281; user report: Exit Game left a black screen). SDL's UIKit start-up
        // calls this main and, when it returns, keeps the UIKit run loop going without
        // ending the process (SDL_uikitappdelegate: the app may only have set up in main),
        // so the window stayed black. The main menu's Exit Game ends WinMain as on Windows;
        // the process then ends here, as the Outpost 2 port's Exit does (its callbacks
        // return SDL_APP_SUCCESS and SDL ends the app). exit() runs the atexit handlers
        // (save_app_settings). The Mac's main returns and the process ends as before.
#ifdef RA2_NATIVE_ENGINE
        // The combined app (lane P106): the thin host goes back to its launcher.
        fprintf(stderr, "app: WinMain returned %d: back to the launcher\n", code);
        fflush(stderr);
        return code;
#else
        fprintf(stderr, "app: WinMain returned %d: exit\n", code);
        fflush(stderr);
        exit(code);
#endif
#endif
        return code;
    }
#endif
    SDL_Window *window = SDL_CreateWindow("RA2", 800, 600, SDL_WINDOW_HIGH_PIXEL_DENSITY);
    SDL_Renderer *renderer = nullptr;
#ifdef __ANDROID__
    if (window) {
        renderer = SDL_CreateRenderer(window, "opengles2");
        if (!renderer) renderer = SDL_CreateRenderer(window, nullptr);
    }
#else
    renderer = window ? SDL_CreateRenderer(window, nullptr) : nullptr;
#endif
    if (!renderer) {
        fprintf(stderr, "window: %s\n", SDL_GetError());
        SDL_Quit();
        return 1;
    }
    printf("data directory: %s\n", data ? data : "(none: pass --data-dir or set RA2_DATA_DIR)");
    bool running = true;
    int frames = 0;
    while (running) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_EVENT_QUIT) running = false;
        }
        SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
        SDL_RenderClear(renderer);
        SDL_RenderPresent(renderer);
        SDL_Delay(16);
        if (smoke && ++frames == 10) running = false;
    }
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}
