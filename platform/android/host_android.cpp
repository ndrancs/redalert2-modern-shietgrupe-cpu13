// SPDX-License-Identifier: GPL-3.0-or-later
// Android implementation of the host's operating-system services
// (host_os.hpp). The Android counterpart of host_apple.mm: the only host file
// with Android-only calls. Like the iOS side of host_apple.mm, Android is an
// app that cannot read an arbitrary folder from one start to the next, so the
// game files are imported into app storage (app_mode.hpp import_game_files);
// the system folder picker that feeds it is the one piece still to be wired to
// the Java activity (an SDL3 dialog or a small SAF bridge).
//
// Storage layout (each folder created by the caller):
//   settings_dir:   <internal files>/RA2Native      (the settings file)
//   game_write_dir: <internal files>/RA2Native/Game  (RA2.INI and saved games)
//   log_dir:        <internal files>/RA2Native/Logs
//   the imported game files live in app_mode.hpp game_data_dir():
//   <settings_dir>/GameData.
#include "../sdl/host_os.hpp"

#include <SDL3/SDL.h>
#include <SDL3/SDL_system.h>

#include <errno.h>
#include <limits.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ucontext.h>
#include <unistd.h>

namespace hostos {

bool fault_pc(void *context, uintptr_t *pc)
{
    if (!context) return false;
#if defined(__aarch64__)
    *pc = (uintptr_t)((ucontext_t *)context)->uc_mcontext.pc;
    return true;
#elif defined(__x86_64__)
    *pc = (uintptr_t)((ucontext_t *)context)->uc_mcontext.gregs[REG_RIP];
    return true;
#else
    return false;
#endif
}

// Android app-private storage: no permission is needed and it survives an
// update (uninstalling removes it). SDL reports the paths once the app is
// initialized; a missing path falls back to the process's working directory so
// a headless test run still has somewhere to write.
static std::string internal_dir()
{
    const char *p = SDL_GetAndroidInternalStoragePath();
    return p && *p ? p : ".";
}

void exclude_from_backup(const char *path)
{
    // Android has no per-file backup exclusion call here; the app's
    // android:allowBackup setting covers it.
    (void)path;
}

std::string executable_path()
{
    char buf[PATH_MAX];
    ssize_t n = readlink("/proc/self/exe", buf, sizeof buf - 1);
    if (n <= 0) return "";
    buf[n] = 0;
    return buf;
}

// Always started from the launcher (or adb am start), never from a terminal.
bool launched_as_app() { return true; }

std::string settings_dir() { return internal_dir() + "/RA2Native"; }
std::string game_write_dir() { return settings_dir() + "/Game"; }
std::string log_dir() { return settings_dir() + "/Logs"; }

// Android cannot exec another copy of the app as a crash dialog (the app is a
// single activity); the report is shown at the next start, as on iOS.
bool start_crash_report(const char *, const char *) { return false; }
bool crash_report_at_next_start() { return true; }
bool relaunch(const char *, const std::vector<std::string> &) { return false; }
void wait_for_process(long) {}
bool relaunch_supported() { return false; }
void reveal_file(const char *) {}

// No system event queue to post into (tests drive SDL events directly).
bool post_system_click(void *, double, double) { return false; }
bool post_system_keys(void *, const char *) { return false; }

// Bring-up: game files are read from a data folder the player points the app
// at (--data-dir / RA2_DATA_DIR / the settings file) or pushed with adb, until
// the SAF importer is wired. Then this returns true and pick_import_folder
// opens the system picker, as on iOS.
bool imports_game_files() { return false; }
bool pick_import_folder(void *, void (*)(void *, const char *), void *) { return false; }

// The whole window is usable for now; display cutouts and the navigation bar
// are handled by the SDL window and the immersive fullscreen mode.
bool usable_rect(void *, Rect *) { return false; }

void watch_audio_interruptions(void (*)(bool)) {}

// One line for the log: the device's total and available memory.
std::string device_report()
{
    FILE *f = fopen("/proc/meminfo", "r");
    if (!f) return "";
    char line[256];
    std::string total, avail;
    while (fgets(line, sizeof line, f)) {
        if (!strncmp(line, "MemTotal:", 9)) total = line;
        else if (!strncmp(line, "MemAvailable:", 13)) avail = line;
    }
    fclose(f);
    for (std::string *s : {&total, &avail}) {
        while (!s->empty() && (s->back() == '\n' || s->back() == ' ')) s->pop_back();
    }
    if (total.empty()) return "";
    return "memory " + total + ", " + avail;
}

// The touch controls are drawn by the SDL host itself (platform/sdl/touch.cpp);
// there is no system toolbar here.
bool toolbar_create(void *, ToolbarItem const *, int, void (*)(int)) { return false; }
void toolbar_set(int, bool, const char *) {}
void toolbar_place(Rect) {}
bool toolbar_hit(double, double) { return false; }
void toolbar_show(bool) {}
void skip_button_create(void *, void (*)()) {}
void skip_button_show(bool) {}
void keys_button_create(void *, void (*)()) {}
void keys_button_show(bool) {}
void keys_button_set(bool) {}
void keys_button_place(Rect) {}

// The activity is in the foreground while the game runs; SDL reports the
// lifecycle events the host handles.
bool app_active() { return true; }

// Android's lifecycle pause is handled through SDL's events; no background
// task request is made here (the game does not keep simulating while paused).
bool background_task_begin(const char *) { return false; }
void background_task_end() {}
bool background_task_expired() { return false; }
double background_time_remaining() { return -1; }

}  // namespace hostos
