// SPDX-License-Identifier: GPL-3.0-or-later
// The mod's [Strings] bridge Ares's CSF merge enumerates (ra2port_mod_string
// in port_core.cpp). CI compiles it with g++.
#include "ra2port/win32_port.hpp"

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <string>

// The bridge is compiled from port_core.cpp; on a plain Linux host the port
// has no os_<platform>.cpp, and progress_count lives in run_progress.cpp (which
// pulls in the run harness). This test supplies only those two symbols.
namespace ra2port {
namespace os {
uint64_t monotonic_ns()
{
    return (uint64_t)std::chrono::duration_cast<std::chrono::nanoseconds>(
               std::chrono::steady_clock::now().time_since_epoch())
        .count();
}
}  // namespace os
void progress_count(const char *, const char *) {}
}  // namespace ra2port

namespace {

int failures = 0;
#define CHECK(condition)                                                                 \
    do {                                                                                 \
        if (!(condition)) {                                                              \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition);     \
            ++failures;                                                                  \
        }                                                                                \
    } while (0)

extern "C" bool ra2port_mod_string(int index, char const **label, char const **text);

}  // namespace

int main()
{
    ra2port::set_mod_dir("/tmp/previous-mod");
    CHECK(ra2port::mod_dir() && std::string(ra2port::mod_dir()) == "/tmp/previous-mod");
    ra2port::set_mod_dir(nullptr); // a vanilla/game swap drops the previous mod root
    CHECK(ra2port::mod_dir() == nullptr);

    char const *label = nullptr;
    char const *text = nullptr;
    CHECK(!ra2port_mod_string(0, &label, &text));          // nothing set yet
    ra2port::set_mod_strings("[Strings]\nGUI:MainMenu=Menu\nTXT_A=override A\n");
    CHECK(ra2port_mod_string(0, &label, &text));
    CHECK(std::string(label) == "GUI:MainMenu" && std::string(text) == "Menu");
    CHECK(ra2port_mod_string(1, &label, &text));
    CHECK(std::string(label) == "TXT_A" && std::string(text) == "override A");
    CHECK(!ra2port_mod_string(2, &label, &text));           // past the end
    CHECK(!ra2port_mod_string(-1, &label, &text));          // a negative index
    ra2port::set_mod_strings("");                          // cleared
    CHECK(!ra2port_mod_string(0, &label, &text));

    if (failures) {
        std::fprintf(stderr, "mod strings: %d check(s) failed\n", failures);
        return 1;
    }
    std::printf("mod strings: all checks passed\n");
    return 0;
}
