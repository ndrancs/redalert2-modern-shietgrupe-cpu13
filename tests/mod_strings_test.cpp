// SPDX-License-Identifier: GPL-3.0-or-later
// The mod's [Strings] bridge Ares's CSF merge enumerates (ra2port_mod_string
// in port_core.cpp). CI compiles it with g++.
#include "ra2port/win32_port.hpp"

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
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
void boost_performance_thread() {}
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
extern "C" int ra2port_mod_active();
extern "C" int ra2port_add_mod_csf(void const *data, unsigned int size, char const *source);

void put32(std::string &out, uint32_t value)
{
    for (unsigned shift = 0; shift < 32; shift += 8) out.push_back(static_cast<char>(value >> shift));
}

std::string make_csf(char const *label, std::u16string const &text)
{
    std::string out;
    put32(out, 0x43534620u); put32(out, 3); put32(out, 1); put32(out, 1); put32(out, 0); put32(out, 0);
    put32(out, 0x4C424C20u); put32(out, 1); put32(out, static_cast<uint32_t>(std::strlen(label)));
    out += label;
    put32(out, 0x53545220u); put32(out, static_cast<uint32_t>(text.size()));
    for (char16_t c : text) {
        uint16_t value = static_cast<uint16_t>(c ^ 0xFFFFu);
        out.push_back(static_cast<char>(value));
        out.push_back(static_cast<char>(value >> 8));
    }
    return out;
}

}  // namespace

int main()
{
    ra2port::set_mod_dir("/tmp/previous-mod");
    CHECK(ra2port::mod_dir() && std::string(ra2port::mod_dir()) == "/tmp/previous-mod");
    CHECK(ra2port_mod_active());
    ra2port::set_mod_dir(nullptr); // a vanilla/game swap drops the previous mod root
    CHECK(ra2port::mod_dir() == nullptr);
    CHECK(!ra2port_mod_active());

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
    unsigned int generation = ra2port_mod_string_generation();
    std::string csf = make_csf("TXT_A", u"CSF text");
    CHECK(ra2port_add_mod_csf(csf.data(), static_cast<unsigned int>(csf.size()), "fixture"));
    CHECK(ra2port_mod_string_generation() != generation);
    std::string csf_add = make_csf("TXT_C", u"archive text");
    CHECK(ra2port::add_mod_csf(csf_add.data(), csf_add.size(), "fixture"));
    unsigned short csf_wide[32] = {};
    CHECK(ra2port_mod_string_utf16("txt_a", csf_wide, 32) == 10);
    CHECK(csf_wide[0] == 'o' && csf_wide[9] == 'A');  // mod.ini [Strings] still wins
    CHECK(ra2port_mod_string_utf16("TXT_C", csf_wide, 32) == 12);
    CHECK(csf_wide[0] == 'a' && csf_wide[11] == 't');
    generation = ra2port_mod_string_generation();
    ra2port::add_mod_string_overrides("[Strings]\nTXT_A=ini wins\nTXT_B=ini only\n");
    CHECK(ra2port_mod_string_generation() != generation);
    CHECK(ra2port_mod_string_utf16("TXT_A", csf_wide, 32) == 8);
    CHECK(csf_wide[0] == 'i' && csf_wide[7] == 's');
    CHECK(ra2port_mod_string_utf16("TXT_B", csf_wide, 32) == 8);
    // Switching profiles clears both the previous CSF layers and INI overlay.
    generation = ra2port_mod_string_generation();
    ra2port::set_mod_strings("[Strings]\nPROFILE_TWO=isolated\n");
    CHECK(ra2port_mod_string_generation() != generation);
    CHECK(ra2port_mod_string_utf16("PROFILE_TWO", csf_wide, 32) == 8);
    CHECK(csf_wide[0] == 'i' && csf_wide[7] == 'd');
    CHECK(ra2port_mod_string_utf16("TXT_C", csf_wide, 32) == -1);
    CHECK(ra2port_mod_string_utf16("TXT_B", csf_wide, 32) == -1);
    generation = ra2port_mod_string_generation();
    std::string utf8_ini = "[Strings]\nTXT_UTF8=A";
    utf8_ini += "\xC3\xA9\xF0\x9F\x98\x80\n";
    ra2port::set_mod_strings(utf8_ini);
    CHECK(ra2port_mod_string_generation() != generation);
    unsigned short wide[8] = {};
    int wide_len = ra2port_mod_string_utf16("txt_utf8", wide, 8);
    CHECK(wide_len == 4);
    CHECK(wide[0] == 0x0041 && wide[1] == 0x00E9 && wide[2] == 0xD83D && wide[3] == 0xDE00 && wide[4] == 0);
    CHECK(ra2port_mod_string_utf16("missing", wide, 8) == -1);
    CHECK(ra2port_mod_string_utf16("txt_utf8", wide, 4) == -3);
    generation = ra2port_mod_string_generation();
    ra2port::set_mod_strings("");                          // cleared
    CHECK(ra2port_mod_string_generation() != generation);
    CHECK(!ra2port_mod_string(0, &label, &text));
    CHECK(ra2port_mod_string_utf16("txt_utf8", wide, 8) == -1);

    if (failures) {
        std::fprintf(stderr, "mod strings: %d check(s) failed\n", failures);
        return 1;
    }
    std::printf("mod strings: all checks passed\n");
    return 0;
}
