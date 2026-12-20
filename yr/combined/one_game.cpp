// SPDX-License-Identifier: GPL-3.0-or-later
// One game (lane Y5; yr/README.md "One game"): the combined app's thin host. It owns the
// process, SDL and the window, and runs one engine at a time: ra2-engine (Red Alert 2, built
// from src/recovered) or yr-engine (Yuri's Revenge, from the pinned ra2-decomp tree), each a
// bundle with the whole game and its own copy of the platform layer, exporting only
// ra2_engine_main (engine_api.h). The main menu's toggle ends the running game through its own
// Exit Game; this host then starts the other engine on the same window, without its start-up
// movies. The game chosen last is kept in the settings ("game=ra2|yr") and starts next time,
// with its movies.
//
// Each start of an engine maps a fresh copy of its bundle (a temporary file, unlinked once
// mapped): the game's globals start as the original's did, with its static initialisers. The
// ended engine's exit handlers run when it ends (its static destructors, Prog_End, the
// settings save); its image stays mapped (its threads may still be parked in it), never called.
//
// ra2yr-one (RA2_NATIVE_ONE_EXECUTABLE, lane Y8): the same host with both engines linked in (the
// design for iOS, where no bundle can be loaded): a start resets the game's own __data/__bss to
// the bytes they held before its first start and runs its initialisers again; an end runs the exit
// handlers registered by its code (its __text, bounded by the engine markers).
//
//   ra2yr-native [--game=ra2|yr] [--engine-dir=<dir>] [--engine-scripts=<s0>,<s1>,...] <the game's options...>
//
// Windows (lane Y16): the engines are DLLs (ra2-engine.dll, yr-engine.dll) exporting only
// ra2_engine_main, beside RA2.exe (target RA2YRNative) and the one SDL3.dll all three share. Each start loads
// a fresh copy of the engine's DLL (copied to %TEMP%: the loader maps a file once per process),
// so the game starts from its static initialisers; an ended engine's exit handlers run through its
// DLL entry point with DLL_PROCESS_DETACH (what FreeLibrary would run: the C runtime's atexit table
// of that DLL, the static destructors), and its image stays loaded, never called again. Copies of
// earlier runs left in %TEMP% are deleted at the next start.
#ifdef _WIN32
#define SDL_MAIN_HANDLED 1
#endif
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>      // iOS: SDL's UIKit start-up calls this file's main (ra2yr-one)
#ifdef _WIN32
#include <windows.h>
#include <direct.h>
#else
#if !RA2_NATIVE_ONE_EXECUTABLE
#include <copyfile.h>
#endif
#include <dlfcn.h>
#if !defined(__ANDROID__)
#include <mach-o/dyld.h>
#include <mach-o/loader.h>
#endif
#endif
#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <limits.h>
#include <sys/stat.h>
#include <map>
#include <string>
#include <vector>
#if defined(__ANDROID__)
#include <android/log.h>
#endif

// The host's messages: logcat on Android (its stderr is not captured there), stderr
// elsewhere. ONE_LOG takes fprintf's (stderr, format, ...) arguments.
static void one_log(const char *format, ...)
{
    va_list args;
    va_start(args, format);
#if defined(__ANDROID__)
    __android_log_vprint(ANDROID_LOG_INFO, "ra2yr-one", format, args);
#else
    vfprintf(stderr, format, args);
#endif
    va_end(args);
}
#define ONE_LOG(...) one_log(__VA_ARGS__)

#include "../../platform/sdl/engine_api.h"
#include "engine_teardown.hpp"
#if RA2_NATIVE_ONE_EXECUTABLE && !defined(__ANDROID__)
#include <mach-o/getsect.h>
#include <mach-o/ldsyms.h>
#endif

#ifndef _WIN32
extern "C" {
// libSystem: the exit handlers registered by code in the given ranges (what dlclose runs).
struct __cxa_range_t { const void *addr; size_t length; };
void __cxa_finalize_ranges(const struct __cxa_range_t ranges[], unsigned int count);
}
#endif
#if defined(__ANDROID__) && RA2_NATIVE_ONE_EXECUTABLE
// The linker's own boundaries of the engines' deferred initialiser sections (objcopy
// made ${engine}e_init): declared at file scope with C linkage, as the linker defines
// them (a block-scope declaration in the anonymous namespace warned as internal).
extern "C" {
extern char __start_ra2e_init[], __stop_ra2e_init[], __start_yre_init[], __stop_yre_init[];
}
// bionic has no __cxa_finalize_ranges: the engines' static-destructor registrations go
// to the engine-scoped table (engine_teardown.hpp), run when that engine ends; the
// host's own go to the C library's table as usual.
extern "C" int __cxa_atexit(void (*call)(void *), void *arg, void *dso)
{
    return engine_teardown::register_handler(call, arg, dso);
}
#endif

namespace {

#ifdef _WIN32
// The UCRT's environment, which the engine DLLs read too (one ucrtbase.dll per process).
int setenv(const char *name, const char *value, int) { return _putenv_s(name, value); }
int unsetenv(const char *name) { return _putenv_s(name, ""); }
#endif

const char *game_key(int game) { return game == RA2_ENGINE_YR ? "yr" : "ra2"; }
const char *game_name(int game) { return game == RA2_ENGINE_YR ? "Yuri's Revenge" : "Red Alert 2"; }

// The settings file the engines' app mode uses (platform/sdl/app_mode.hpp settings_path).
std::string settings_path()
{
    const char *s = getenv("RA2_NATIVE_SETTINGS");
    if (s && *s) return s;
#ifdef _WIN32
    const char *appdata = getenv("APPDATA");     // host_win.cpp settings_dir: %APPDATA%\RA2Native
    return std::string(appdata ? appdata : ".") + "\\RA2Native\\settings";
#elif defined(__ANDROID__)
    // The same settings file the launcher and the engine host use: Documents/Ra2Native
    // on the shared storage when it exists (the launcher writes the game choice there),
    // else the app's private one. Never a desktop HOME path.
    // The env var is not set in every Android app process; the primary shared
    // storage's path is fixed, so both are tried.
    const char *roots[2] = {getenv("EXTERNAL_STORAGE"), "/storage/emulated/0"};
    for (const char *root : roots) {
        if (!root || !*root) continue;
        std::string shared = std::string(root) + "/Documents/Ra2Native/settings";
        if (access(shared.c_str(), F_OK) == 0) return shared;
    }
    // The app host keeps its data in Documents/Ra2Native (host_android.cpp); without
    // a readable file there yet, that is still the one place it will be. (SDL's
    // internal-storage call is not used: it was a link-closure trap in the combined
    // library - 'unrecovered SDL_GetAndroidInternalStoragePath reached'.)
    return "/storage/emulated/0/Documents/Ra2Native/settings";
#else
    const char *home = getenv("HOME");
    return std::string(home ? home : "") + "/Library/Application Support/RA2Native/settings";
#endif
}
void make_dir(std::string const &dir)
{
#ifdef _WIN32
    _mkdir(dir.c_str());
#else
    mkdir(dir.c_str(), 0755);
#endif
}
std::string read_setting(const char *key)
{
    FILE *f = fopen(settings_path().c_str(), "r");
    if (!f) return "";
    char line[4096];
    std::string found;
    size_t n = strlen(key);
    while (fgets(line, sizeof line, f)) {
        if (!strncmp(line, key, n) && line[n] == '=') {
            found = line + n + 1;
            while (!found.empty() && (found.back() == '\n' || found.back() == '\r')) found.pop_back();
        }
    }
    fclose(f);
    return found;
}
// key=value, the file's other lines kept (the engines own them).
void write_setting(const char *key, const char *value)
{
    std::string path = settings_path();
    std::vector<std::string> lines;
    bool replaced = false;
    size_t n = strlen(key);
    if (FILE *f = fopen(path.c_str(), "r")) {
        char line[4096];
        while (fgets(line, sizeof line, f)) {
            std::string l = line;
            while (!l.empty() && (l.back() == '\n' || l.back() == '\r')) l.pop_back();
            if (!strncmp(l.c_str(), key, n) && l.size() > n && l[n] == '=') {
                l = std::string(key) + "=" + value;
                replaced = true;
            }
            lines.push_back(l);
        }
        fclose(f);
    } else {
        lines.push_back("# Red Alert 2 (native) settings: written by the app");
    }
    if (!replaced) lines.push_back(std::string(key) + "=" + value);
    size_t slash = path.find_last_of("/\\");
    if (slash != std::string::npos) {
        std::string dir = path.substr(0, slash);
        for (size_t i = 1; i <= dir.size(); ++i)
            if (i == dir.size() || dir[i] == '/' || dir[i] == '\\') make_dir(dir.substr(0, i));
    }
    std::string tmp = path + ".tmp";
    FILE *f = fopen(tmp.c_str(), "w");
    if (!f) return;
    for (auto const &l : lines) fprintf(f, "%s\n", l.c_str());
    fclose(f);
#ifdef _WIN32
    MoveFileExA(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING);
#else
    rename(tmp.c_str(), path.c_str());
#endif
}

std::string executable_dir()
{
#ifdef _WIN32
    char buf[MAX_PATH];
    DWORD n = GetModuleFileNameA(nullptr, buf, sizeof buf);
    std::string path(buf, n);
    size_t slash = path.find_last_of("/\\");
    return slash == std::string::npos ? "." : path.substr(0, slash);
#endif
#ifndef _WIN32
    char buf[4096];
#if defined(__ANDROID__)
    ssize_t n = readlink("/proc/self/exe", buf, sizeof buf - 1);   // no dyld on Android
    if (n <= 0) return ".";
    buf[n] = 0;
#else
    uint32_t size = sizeof buf;
    if (_NSGetExecutablePath(buf, &size) != 0) return ".";
#endif
    char real[PATH_MAX];
    std::string path = realpath(buf, real) ? real : buf;
    size_t slash = path.rfind('/');
    return slash == std::string::npos ? "." : path.substr(0, slash);
#endif
}

struct Engine {
    void *handle = nullptr;
    ra2_engine_main_fn main = nullptr;
    const void *base = nullptr;     // its Mach-O header
};

#ifdef _WIN32
std::string temp_dir()
{
    char buf[MAX_PATH];
    DWORD n = GetTempPathA(sizeof buf, buf);
    std::string dir = n ? std::string(buf, n) : std::string(".\\");
    if (dir.back() != '\\' && dir.back() != '/') dir += '\\';
    return dir;
}
// Copies of the engines left by earlier runs (a loaded DLL cannot be deleted): those no process
// has loaded any more go now.
void delete_stale_copies()
{
    std::string dir = temp_dir();
    WIN32_FIND_DATAA found;
    HANDLE h = FindFirstFileA((dir + "ra2yr-*.dll").c_str(), &found);
    if (h == INVALID_HANDLE_VALUE) return;
    do DeleteFileA((dir + found.cFileName).c_str());
    while (FindNextFileA(h, &found));
    FindClose(h);
}
// A fresh image of the engine's DLL: a copy under a new name per start.
bool load_engine(std::string const &dir, int game, int serial, Engine &out)
{
    std::string dll = dir + "\\" + (game == RA2_ENGINE_YR ? "yr-engine.dll" : "ra2-engine.dll");
    char copy[MAX_PATH];
    snprintf(copy, sizeof copy, "%sra2yr-%lu-%d-%s.dll", temp_dir().c_str(), (unsigned long)GetCurrentProcessId(), serial, game_key(game));
    if (!CopyFileA(dll.c_str(), copy, FALSE)) {
        ONE_LOG("one-game: cannot copy %s: error %lu\n", dll.c_str(), (unsigned long)GetLastError());
        return false;
    }
    HMODULE module = LoadLibraryA(copy);
    if (!module) {
        ONE_LOG("one-game: %s: LoadLibrary error %lu\n", dll.c_str(), (unsigned long)GetLastError());
        DeleteFileA(copy);
        return false;
    }
    auto entry = (ra2_engine_main_fn)(void *)GetProcAddress(module, "ra2_engine_main");
    if (!entry) {
        ONE_LOG("one-game: %s has no ra2_engine_main\n", dll.c_str());
        return false;
    }
    out.handle = module;
    out.main = entry;
    out.base = module;
    return true;
}

// The ended engine's exit handlers: its DLL entry point (the C runtime's DllMainCRTStartup) with
// DLL_PROCESS_DETACH, as FreeLibrary would call it, but the image stays loaded (a thread of it may
// still be parked there). The runtime runs the DLL's own atexit table: the static destructors,
// Prog_End, the app settings' save. At the process's exit the loader's own detach finds it done.
void finalize_engine(Engine const &e)
{
    const unsigned char *base = (const unsigned char *)e.base;
    const IMAGE_DOS_HEADER *dos = (const IMAGE_DOS_HEADER *)base;
    const IMAGE_NT_HEADERS *nt = (const IMAGE_NT_HEADERS *)(base + dos->e_lfanew);
    DWORD rva = nt->OptionalHeader.AddressOfEntryPoint;
    if (!rva) return;
    typedef BOOL (WINAPI *DllEntry)(HINSTANCE, DWORD, LPVOID);
    ((DllEntry)(void *)(base + rva))((HINSTANCE)e.handle, DLL_PROCESS_DETACH, nullptr);
}
#elif !RA2_NATIVE_ONE_EXECUTABLE
// A fresh image of the bundle: dyld maps a file once per process, so each start copies it.
bool load_engine(std::string const &dir, int game, int serial, Engine &out)
{
    std::string bundle = dir + "/" + (game == RA2_ENGINE_YR ? "yr-engine.so" : "ra2-engine.so");
    const char *tmpdir = getenv("TMPDIR");
    char copy[1024];
    snprintf(copy, sizeof copy, "%s/ra2yr-%d-%d-%s.so", tmpdir && *tmpdir ? tmpdir : "/tmp", (int)getpid(), serial, game_key(game));
    if (copyfile(bundle.c_str(), copy, nullptr, COPYFILE_DATA | COPYFILE_STAT) != 0) {
        ONE_LOG("one-game: cannot copy %s: %s\n", bundle.c_str(), strerror(errno));
        return false;
    }
    void *handle = dlopen(copy, RTLD_NOW | RTLD_LOCAL);
    unlink(copy);
    if (!handle) {
        ONE_LOG("one-game: %s: %s\n", bundle.c_str(), dlerror());
        return false;
    }
    auto entry = (ra2_engine_main_fn)dlsym(handle, "ra2_engine_main");
    Dl_info info = {};
    if (!entry || !dladdr((const void *)entry, &info)) {
        ONE_LOG("one-game: %s has no ra2_engine_main\n", bundle.c_str());
        return false;
    }
    out.handle = handle;
    out.main = entry;
    out.base = info.dli_fbase;
    return true;
}

// The ended engine's exit handlers (atexit and C++ static destructors registered by its code),
// as dlclose or exit would run them, now rather than at the process's exit over another game.
void finalize_engine(Engine const &e)
{
    const struct mach_header_64 *h = (const struct mach_header_64 *)e.base;
    std::vector<__cxa_range_t> ranges;
    const uint8_t *c = (const uint8_t *)(h + 1);
    intptr_t slide = 0;
    for (int pass = 0; pass < 2; ++pass) {
        c = (const uint8_t *)(h + 1);
        for (uint32_t i = 0; i < h->ncmds; ++i) {
            const struct load_command *lc = (const struct load_command *)c;
            if (lc->cmd == LC_SEGMENT_64) {
                const struct segment_command_64 *s = (const struct segment_command_64 *)c;
                if (pass == 0 && !strcmp(s->segname, "__TEXT")) slide = (intptr_t)((uintptr_t)h - s->vmaddr);
                if (pass == 1 && s->vmsize && strcmp(s->segname, "__LINKEDIT") && strcmp(s->segname, "__PAGEZERO"))
                    ranges.push_back({(const void *)(s->vmaddr + slide), (size_t)s->vmsize});
            }
            c += lc->cmdsize;
        }
    }
    __cxa_finalize_ranges(ranges.data(), (unsigned)ranges.size());
}
#endif


#if RA2_NATIVE_ONE_EXECUTABLE
// The engines linked in (yr/combined.cmake): their entries and their section markers.
extern "C" {
int ra2_engine_main_ra2(int, char **, struct ra2_engine_host *);
int ra2_engine_main_yr(int, char **, struct ra2_engine_host *);
extern int ra2_data_begin, ra2_data_end, ra2_bss_begin, ra2_bss_end, ra2_common_begin, ra2_common_end;
extern int yr_data_begin, yr_data_end, yr_bss_begin, yr_bss_end, yr_common_begin, yr_common_end;
void ra2_text_begin(void); void ra2_text_end(void);
void yr_text_begin(void); void yr_text_end(void);
}
struct Span { uint8_t *begin; uint8_t *end; std::vector<uint8_t> pristine; };
struct Linked {
    ra2_engine_main_fn main;
    const char *init_section;
    Span data, bss, common;
    const void *text_begin, *text_end;
    bool started = false;
};
Linked linked[2] = {
    {ra2_engine_main_ra2, "__ra2e_init", {(uint8_t *)&ra2_data_begin, (uint8_t *)(&ra2_data_end + 1), {}},
     {(uint8_t *)&ra2_bss_begin, (uint8_t *)(&ra2_bss_end + 1), {}},
     {(uint8_t *)&ra2_common_begin, (uint8_t *)(&ra2_common_end + 1), {}}, (const void *)ra2_text_begin, (const void *)ra2_text_end},
    {ra2_engine_main_yr, "__yre_init", {(uint8_t *)&yr_data_begin, (uint8_t *)(&yr_data_end + 1), {}},
     {(uint8_t *)&yr_bss_begin, (uint8_t *)(&yr_bss_end + 1), {}},
     {(uint8_t *)&yr_common_begin, (uint8_t *)(&yr_common_end + 1), {}}, (const void *)yr_text_begin, (const void *)yr_text_end},
};
// Before the game's first start its spans are as the image has them (dyld has bound them, no
// initialiser of the game has run): kept; each later start copies them back. Then its initialisers.
void start_linked(int game)
{
    Linked &l = linked[game];
    for (Span *s : {&l.data, &l.bss, &l.common}) {
        if (s->end <= s->begin) { ONE_LOG("one-game: %s: bad engine span\n", game_key(game)); abort(); }
        if (!l.started) s->pristine.assign(s->begin, s->end);
        else memcpy(s->begin, s->pristine.data(), s->pristine.size());
    }
    unsigned long size = 0;
#if defined(__ANDROID__)
    // ELF: the linker boundaries of the section objcopy made (${engine}e_init), declared
    // at file scope above.
    uint8_t *start = game == RA2_ENGINE_RA2 ? (uint8_t *)__start_ra2e_init : (uint8_t *)__start_yre_init;
    size = (unsigned long)((game == RA2_ENGINE_RA2 ? __stop_ra2e_init : __stop_yre_init) - (char *)start);
#else
    uint8_t *start = getsectiondata(&_mh_execute_header, "__DATA", l.init_section, &size);
#endif
    typedef void (*Initialiser)(void);
    for (unsigned long i = 0; i < size / sizeof(Initialiser); ++i) {
        // Each one named before it runs: after a fault, the last line is the culprit.
        ONE_LOG("one-game: %s initialiser %lu at %p\n", game_key(game), i, (void *)((Initialiser *)start)[i]);
        ((Initialiser *)start)[i]();
    }
    ONE_LOG("one-game: %s engine %s: data %zu + bss %zu + common %zu bytes, %lu initialisers\n", game_key(game),
            l.started ? "reset" : "first start", l.data.pristine.size(), l.bss.pristine.size(), l.common.pristine.size(),
            size / sizeof(Initialiser));
    l.started = true;
}
void finalize_linked(int game, int generation = -1)
{
#if defined(__ANDROID__)
    // bionic: the exit handlers registered by this engine generation (engine_teardown.hpp),
    // newest first, exactly once. No global finalize, no range finalizer.
    auto log_handler = [](engine_teardown::Handler const &handler, int index, int count) {
        ONE_LOG("one-game: %s teardown handler %d/%d callback %p arg %p start\n", game_key(handler.engine),
                index + 1, count, (void *)handler.call, handler.arg);
    };
    int ran = engine_teardown::finalize(game, generation, log_handler);
    ONE_LOG("one-game: %s teardown: %d exit handler(s) run\n", game_key(game), ran);
#else
    Linked const &l = linked[game];
    uintptr_t a = (uintptr_t)l.text_begin, b = (uintptr_t)l.text_end;
    __cxa_range_t range = {(const void *)(a < b ? a : b), (size_t)(a < b ? b - a : a - b) + 16};
    __cxa_finalize_ranges(&range, 1);
#endif
}
#endif
}  // namespace

int main(int argc, char **argv)
{
#if defined(__ANDROID__) && RA2_NATIVE_ONE_EXECUTABLE
    // Our interposed __cxa_atexit records engine registrations; everything registered
    // outside an engine goes to the C library's own table through this.
    engine_teardown::set_real_register((int (*)(void (*)(void *), void *, void *))dlsym(RTLD_NEXT, "__cxa_atexit"));
#endif
    int game = -1;
    std::string engine_dir = executable_dir();
    bool test_run = false;
    long run_seconds = 0;
    std::vector<std::string> scripts;
    std::vector<char *> args;
    args.push_back(argv[0]);
    for (int i = 1; i < argc; ++i) {
        if (!strcmp(argv[i], "--game=ra2")) game = RA2_ENGINE_RA2;
        else if (!strcmp(argv[i], "--game=yr")) game = RA2_ENGINE_YR;
        else if (!strncmp(argv[i], "--engine-dir=", 13)) engine_dir = argv[i] + 13;
        // Test runs: one input script per engine start, in order (the host reads its script
        // afresh in each engine: its lines count that engine's dialogs and frames).
        else if (!strncmp(argv[i], "--engine-scripts=", 17)) {
            std::string list = argv[i] + 17;
            for (size_t at = 0; at <= list.size();) {
                size_t comma = list.find(',', at);
                if (comma == std::string::npos) comma = list.size();
                scripts.push_back(list.substr(at, comma - at));
                at = comma + 1;
            }
        }
        else {
            if (!strncmp(argv[i], "--run-to=", 9)) test_run = true;
            if (!strncmp(argv[i], "--run-seconds=", 14)) run_seconds = atol(argv[i] + 14);
            args.push_back(argv[i]);
        }
    }
    args.push_back(nullptr);
    // The settings are the app's; a test run keeps its hands off the user's unless it names a file.
    bool persist = !test_run || (getenv("RA2_NATIVE_SETTINGS") && *getenv("RA2_NATIVE_SETTINGS"));
    if (game < 0) {
        std::string saved = persist ? read_setting("game") : "";
        game = saved == "yr" ? RA2_ENGINE_YR : RA2_ENGINE_RA2;
        ONE_LOG("one-game: starting %s (%s)\n", game_name(game), saved.empty() ? "default" : "the game chosen last");
    } else {
        ONE_LOG("one-game: starting %s (--game)\n", game_name(game));
    }
    if (persist) write_setting("game", game_key(game));
#ifdef _WIN32
    SDL_SetMainReady();
    delete_stale_copies();
#endif
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS)) {
        ONE_LOG("SDL_Init: %s\n", SDL_GetError());
        return 1;
    }
    const char *dump = getenv("RA2_NATIVE_WINDOW_DUMP");
    std::string dump_prefix = dump ? dump : "";
    void *window = nullptr;
    bool first = true;
    Uint64 started_ms = SDL_GetTicks();
    for (int serial = 0;; ++serial) {
        Engine e;
#if RA2_NATIVE_ONE_EXECUTABLE
        (void)engine_dir;
        e.main = linked[game].main;     // (its reset and initialisers: below, once its environment is set)
#else
        if (!load_engine(engine_dir, game, serial, e)) return 71;
#endif
        ra2_engine_host host = {};
        host.version = RA2_ENGINE_API_VERSION;
        host.game = game;
        host.window = window;
        host.skip_intro = first ? 0 : 1;
        host.toggle_label = game == RA2_ENGINE_YR ? "Play Red Alert 2" : "Play Yuri's Revenge";
        if (!scripts.empty()) {
            std::string script = serial < (int)scripts.size() ? scripts[serial] : "";
            if (script.empty()) unsetenv("RA2_NATIVE_INPUT_SCRIPT");
            else setenv("RA2_NATIVE_INPUT_SCRIPT", script.c_str(), 1);
        }
        // Test runs' window dumps (RA2_NATIVE_WINDOW_DUMP=<prefix>): each engine numbers its own
        // from 0, so each start writes under <prefix>-e<n>.
        if (!dump_prefix.empty()) setenv("RA2_NATIVE_WINDOW_DUMP", (dump_prefix + "-e" + std::to_string(serial)).c_str(), 1);
        ONE_LOG("one-game: engine %d: %s%s\n", serial, game_name(game), first ? "" : " (after a swap: no start-up movies)");
        fflush(stderr);
        // A test run's time limit (--run-seconds) is the whole run's: each engine gets what is left.
        std::vector<char *> engine_args = args;
        char seconds_arg[64];
        if (run_seconds > 0) {
            long left = run_seconds - (long)((SDL_GetTicks() - started_ms) / 1000);
            snprintf(seconds_arg, sizeof seconds_arg, "--run-seconds=%ld", left < 1 ? 1 : left);
            for (char *&a : engine_args)
                if (a && !strncmp(a, "--run-seconds=", 14)) a = seconds_arg;
        }
#if defined(__ANDROID__)
        // The engine's ownership scope opens before its initialisers run: what they register
        // (static destructors) is this engine generation's (A06, reopened by the audit).
        int generation = engine_teardown::enter(game);
#endif
#if RA2_NATIVE_ONE_EXECUTABLE
        // The game's data reset and initialisers run now, after this start's environment (input
        // script, window dump prefix) is set: initialisers read it, as at a process start.
        start_linked(game);
#endif
        int code = e.main((int)engine_args.size() - 1, engine_args.data(), &host);
#if defined(__ANDROID__)
        engine_teardown::leave();
#endif
        if (!host.swap) {
            ONE_LOG("one-game: %s ended (%d)\n", game_name(game), code);
#ifdef _WIN32
            // Its exit handlers now, while its threads still run (ExitProcess would run them in the
            // DLL's detach after ending every other thread), then its threads.
            finalize_engine(e);
            if (host.stop_threads) host.stop_threads();
#endif
#if defined(__ANDROID__)
            // The process ends: this engine's handlers run now (they were not given to
            // the C library's table).
            finalize_linked(game, generation);
#endif
            SDL_Quit();
            return code;
        }
        window = host.window;
#if RA2_NATIVE_ONE_EXECUTABLE
        finalize_linked(game, generation);
#else
        finalize_engine(e);
#endif
        // Then its threads (lane Y9): the exit handlers have asked its own to end (Prog_End's
        // Kill_Mouse_Thread); the timers and the port's threads it left are ended here, so none
        // runs into the game's next start (a reset of its data in place, ra2yr-one).
        if (host.stop_threads) {
            int left = host.stop_threads();
            if (left) ONE_LOG("one-game: %s left %d thread(s) running\n", game_name(game), left);
        }
        game = game == RA2_ENGINE_YR ? RA2_ENGINE_RA2 : RA2_ENGINE_YR;
        if (persist) write_setting("game", game_key(game));
        ONE_LOG("one-game: swap: %s next\n", game_name(game));
        first = false;
    }
}
