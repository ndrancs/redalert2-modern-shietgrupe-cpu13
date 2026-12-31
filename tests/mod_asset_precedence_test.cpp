// SPDX-License-Identifier: GPL-3.0-or-later
// Host regression test for the mod resource resolver (port/src/port_core.cpp):
// read precedence (mod > write folder > installation), the merged directory
// listing, case-insensitive lookup, the write overlay and the missing-file
// result. POSIX host only (CI's Ubuntu runner); it compiles the port's own
// resolver, not a copy of it:
//
//   g++ -std=c++17 -Wall -Wextra -I port/include -I port/src
//       tests/mod_asset_precedence_test.cpp port/src/port_core.cpp port/src/mod_resources.cpp port/src/mix_reader.cpp port/src/mod_game_mode.cpp
//       -o /tmp/mod_asset_precedence_test
//   /tmp/mod_asset_precedence_test
//
// The host test validates the rename adapter that CCFileClass calls before
// searching entry names inside a MIX, but it does not link the game's MIX
// reader or prove end-to-end archive entry precedence. The synthetic MIX files
// below prove which archive file the resolver hands the engine; MixFileClass's
// internal ordering remains an engine-runtime check.
#include "os.hpp"
#include "ra2port/map_catalog.hpp"
#include "ra2port/game_modes.hpp"
#include "ra2port/mix_reader.hpp"
#include "ra2port/win32_port.hpp"

#include <cctype>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <map>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

extern "C" bool ra2port_mod_source(const char *file, int index, const char **archive);

// The resolver is compiled from port_core.cpp; on a plain Linux host the port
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
#define CHECK_PATH(got, want)                                                             \
    do {                                                                                 \
        std::string g = (got), w = (want);                                                \
        if (g != w) {                                                                     \
            std::fprintf(stderr, "FAIL %s:%d: %s == %s\n", __FILE__, __LINE__, g.c_str(), \
                         w.c_str());                                                      \
            ++failures;                                                                  \
        }                                                                                \
    } while (0)

// ---------------------------------------------------------------------------
// A scratch tree and small file helpers (the mod importer's test has the same
// shape; nothing here touches a real game installation).
// ---------------------------------------------------------------------------

std::string fresh_dir(const char *tag)
{
    std::string t = std::string("/tmp/") + tag + "-XXXXXX";
    std::vector<char> buffer(t.begin(), t.end());
    buffer.push_back('\0');
    if (!mkdtemp(buffer.data())) return std::string();
    return std::string(buffer.data());
}

void mkdir_p(const std::string &p)
{
    for (size_t i = 1; i <= p.size(); ++i) {
        if (i != p.size() && p[i] != '/') continue;
        std::string part = p.substr(0, i);
        if (!part.empty()) mkdir(part.c_str(), 0755);
    }
}

void write_file(const std::string &p, const std::string &data)
{
    size_t slash = p.find_last_of('/');
    if (slash != std::string::npos) mkdir_p(p.substr(0, slash));
    FILE *f = fopen(p.c_str(), "wb");
    if (!f) {
        std::fprintf(stderr, "FAIL: cannot create %s\n", p.c_str());
        ++failures;
        return;
    }
    if (!data.empty()) fwrite(data.data(), 1, data.size(), f);
    fclose(f);
}

std::string read_file(const std::string &p)
{
    std::string out;
    if (FILE *f = fopen(p.c_str(), "rb")) {
        char buf[4096];
        size_t n;
        while ((n = fread(buf, 1, sizeof buf, f)) > 0) out.append(buf, n);
        fclose(f);
    }
    return out;
}

void remove_tree(const std::string &p)
{
    struct stat st;
    if (lstat(p.c_str(), &st) != 0) return;
    if (S_ISDIR(st.st_mode)) {
        if (DIR *d = opendir(p.c_str())) {
            while (struct dirent *e = readdir(d)) {
                if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
                remove_tree(p + "/" + e->d_name);
            }
            closedir(d);
        }
        rmdir(p.c_str());
    } else {
        unlink(p.c_str());
    }
}

std::string lower_of(std::string s)
{
    for (char &c : s) c = (char)tolower((unsigned char)c);
    return s;
}

// The resolver writes into a caller buffer, as the Win32 seam does.
std::string host(const char *game_path)
{
    char out[1024];
    ra2port::host_path(game_path, out, sizeof out);
    return out;
}

std::string host_write(const char *game_path)
{
    char out[1024];
    ra2port::host_path_write(game_path, out, sizeof out);
    return out;
}

// The merged listing FindFirstFileA builds (port/src/kernel32.cpp find_next):
// layer_dirs in order, a name listed once (case-insensitively), first spelling
// wins.
std::map<std::string, std::string> merged_listing(const std::string &host_dir)
{
    std::map<std::string, std::string> seen;
    for (const std::string &dir : ra2port::layer_dirs(host_dir)) {
        DIR *d = opendir(dir.c_str());
        if (!d) continue;
        while (struct dirent *e = readdir(d)) {
            if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
            seen.emplace(lower_of(e->d_name), e->d_name);
        }
        closedir(d);
    }
    return seen;
}

// ---------------------------------------------------------------------------
// A synthetic MIX archive: the classic unencrypted Westwood header
// (uint16 entry count, uint32 data size, {CRC, offset, size} per entry, then
// the entries' data; offsets are from the data start). The CRC is the standard
// reflected CRC-32 of the upper-cased name, which is how MixFileClass keys
// entries. One entry, so the header's first word (the count) is not zero - the
// reader's alternate-header branch.
// ---------------------------------------------------------------------------

uint32_t mix_crc32(const std::string &name)
{
    static uint32_t table[256];
    static bool ready = false;
    if (!ready) {
        for (uint32_t i = 0; i < 256; ++i) {
            uint32_t c = i;
            for (int k = 0; k < 8; ++k) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            table[i] = c;
        }
        ready = true;
    }
    uint32_t crc = 0xFFFFFFFFu;
    for (unsigned char ch : name) {
        unsigned char up = (unsigned char)toupper(ch);
        crc = (crc >> 8) ^ table[(crc ^ up) & 0xFF];
    }
    size_t tail = name.size() % 4;
    if (tail) {
        crc = (crc >> 8) ^ table[(crc ^ tail) & 0xff];
        for (size_t i = tail + 1; i < 4; ++i)
            crc = (crc >> 8) ^ table[(crc ^ toupper(name[name.size() - tail])) & 0xff];
    }
    return ~crc;
}

std::string make_mix(const std::string &entry_name, const std::string &entry_data)
{
    std::string out;
    auto u16 = [&](uint16_t v) {
        out.push_back((char)(v & 0xFF));
        out.push_back((char)(v >> 8));
    };
    auto u32 = [&](uint32_t v) {
        for (int i = 0; i < 4; ++i) out.push_back((char)((v >> (8 * i)) & 0xFF));
    };
    u16(1);                                        // one entry
    u32((uint32_t)entry_data.size());               // data size
    u32(mix_crc32(entry_name));                     // entry CRC
    u32(0);                                        // offset from the data start
    u32((uint32_t)entry_data.size());               // entry size
    out += entry_data;
    return out;
}

// ---------------------------------------------------------------------------
// The fixture: one installation, one mod, one write folder. Every name below
// is fixed here only; no game data is used.
// ---------------------------------------------------------------------------

struct Tree {
    std::string root, install, mod, write;
    std::string install_mix, mod_mix, write_mix;   // the synthetic archives' bytes
};

bool build_tree(Tree &t)
{
    t.root = fresh_dir("ra2modprec");
    if (t.root.empty()) return false;
    t.install = t.root + "/install";
    t.mod = t.root + "/mod";
    t.write = t.root + "/write";

    for (const char *art : {"unit.shp", "unit.vxl", "unit.hva", "unit.pal", "opaque.rff"}) {
        write_file(t.install + "/" + art, "base");
        write_file(t.write + "/" + art, "overlay");
        write_file(t.mod + "/" + art, "custom");
    }

    // The installation: loose files, a base MIX and a bootstrap MIX.
    write_file(t.install + "/rules.ini", "install rules");
    write_file(t.install + "/ART.INI", "install art");              // upper case on disk
    write_file(t.install + "/ra2.mix", "base ra2.mix");
    write_file(t.install + "/expandmd02.mix", "base expandmd02");
    write_file(t.install + "/expandmd03.mix", "base expandmd03");
    write_file(t.install + "/maps/a.map", "install a");
    write_file(t.install + "/maps/shared.map", "install shared");
    write_file(t.install + "/strings/ra2md.csf", "install csf");
    write_file(t.install + "/data/sub/deep.ini", "install deep");
    t.install_mix = make_mix("rules.ini", "base mix rules");
    write_file(t.install + "/expandmd01.mix", t.install_mix);

    // The mod: same-name loose files and a same-name bootstrap MIX, a
    // differently-cased folder, a folder the installation lacks.
    write_file(t.mod + "/rules.ini", "mod rules");
    write_file(t.mod + "/RA2MD.INI", "mod defaults");
    write_file(t.mod + "/only-mod.ini", "mod only");
    write_file(t.mod + "/maps/b.map", "mod b");
    write_file(t.mod + "/maps/Shared.MAP", "mod shared");           // the spelling the mod wins with
    write_file(t.mod + "/STRINGS/RA2MD.CSF", "mod csf");
    write_file(t.mod + "/newdir/new.ini", "mod new");
    write_file(t.mod + "/expandmo97.mix", "mod expandmo97");
    t.mod_mix = make_mix("rules.ini", "mod mix rules");
    write_file(t.mod + "/EXPANDMD01.MIX", t.mod_mix);               // upper case on disk

    // The write folder: a twin of an installation file, a twin of the mod's
    // MIX, files the other layers lack, and a folder twin.
    write_file(t.write + "/rules.ini", "write rules");
    write_file(t.write + "/ra2md.ini", "player settings");
    write_file(t.write + "/art.ini", "write art");                  // lower case twin of install ART.INI
    write_file(t.write + "/saved/game.sav", "write save");
    write_file(t.write + "/maps/c.map", "write c");
    write_file(t.write + "/maps/shared.map", "write shared");
    t.write_mix = make_mix("rules.ini", "write mix rules");
    write_file(t.write + "/expandmd01.mix", t.write_mix);
    write_file(t.write + "/expandmd02.mix", "write expandmd02");    // installation has it too
    return true;
}

// ---------------------------------------------------------------------------

void test_read_precedence(const Tree &t)
{
    ra2port::set_data_dir(t.install.c_str());
    ra2port::set_mod_dir(t.mod.c_str());
    ra2port::set_write_dir(t.write.c_str());

    for (const char *art : {"UNIT.SHP", "UNIT.VXL", "UNIT.HVA", "UNIT.PAL", "OPAQUE.RFF"})
        CHECK(read_file(host(art)) == "custom");
    std::string bytes = read_file(host("expandmd01.mix"));
    ra2port::MixReader archive;
    CHECK(archive.open(std::vector<uint8_t>(bytes.begin(), bytes.end())));
    auto entry = archive.find_name("RULES.INI");
    CHECK(entry && bytes.substr(archive.data_start() + entry->offset, entry->size) == "mod mix rules");
    std::vector<ra2port::CatalogMap> rows;
    std::string catalog = t.root + "/maps.tsv", header = "RA2MAP1\t2\t" + t.mod + "\n";
    write_file(catalog, header + "3\t4\tMaps/A/Twin.yrm\tWest\n2\t2\tMaps/B/Twin.mpr\tEast\n");
    CHECK(ra2port::read_map_catalog(catalog, t.mod.c_str(), rows));
    CHECK(rows.size() == 2 && rows[0].file == "Maps\\A\\Twin.yrm" && rows[0].min == 3 &&
          rows[0].max == 4 && rows[1].description == "East");
    CHECK(!ra2port::read_map_catalog(catalog, t.install.c_str(), rows));
    for (const char *tail : {"", "2\t4\t../escape.map\tBad\n", "2\t4\tA.MAP\tDuplicate\n",
                            "7\t3\tb.map\tBad limits\n", "2\t8\tb.map\tTruncated"}) {
        write_file(catalog, header + "2\t4\ta.map\tOne\n" + tail);
        CHECK(!ra2port::read_map_catalog(catalog, t.mod.c_str(), rows));
        CHECK(rows.size() == 2 && rows[1].description == "East");
    }
    // All three layers have it: the mod's file is read.
    CHECK_PATH(host("rules.ini"), t.mod + "/rules.ini");
    CHECK(read_file(host("rules.ini")) == "mod rules");
    // Per-game settings written by the player remain in the write overlay.
    CHECK_PATH(host("RA2MD.INI"), t.write + "/ra2md.ini");
    CHECK(read_file(host("RA2MD.INI")) == "player settings");
    // The write folder beats the installation (the installation spells it ART.INI).
    CHECK_PATH(host("art.ini"), t.write + "/art.ini");
    CHECK(read_file(host("art.ini")) == "write art");
    // Only the installation has this one.
    CHECK_PATH(host("ra2.mix"), t.install + "/ra2.mix");
    // A deep path keeps each existing component's spelling.
    CHECK_PATH(host("data/sub/deep.ini"), t.install + "/data/sub/deep.ini");
    // The mod's file in a folder the installation does not have is still found
    // (the mod twin is resolved before the installation's missing folder decides).
    CHECK_PATH(host("newdir/new.ini"), t.mod + "/newdir/new.ini");
    CHECK(ra2port::host_path_missing() == 0);
    // A mod-only file.
    CHECK_PATH(host("only-mod.ini"), t.mod + "/only-mod.ini");
    // The write folder's file below a folder the installation lacks.
    CHECK_PATH(host("saved/game.sav"), t.write + "/saved/game.sav");
    // A folder path: the mod twin is files only; the write twin (a folder) is
    // taken, the installation's spelling otherwise.
    CHECK_PATH(host("maps"), t.write + "/maps");
    CHECK_PATH(host("strings"), t.install + "/strings");    // mod/STRINGS is a folder: not taken for the folder itself
}

void test_mix_archive_precedence(const Tree &t)
{
    // The same archive file name in all three layers: the mod's bytes are what
    // the engine opens (Init_Bootstrap_Mixfiles constructs ExpandMix from these).
    CHECK_PATH(host("expandmd01.mix"), t.mod + "/EXPANDMD01.MIX");
    CHECK(read_file(host("expandmd01.mix")) == t.mod_mix);
    CHECK(t.mod_mix != t.install_mix && t.mod_mix != t.write_mix && t.install_mix != t.write_mix);
    // Write and installation: the write folder's twin.
    CHECK_PATH(host("expandmd02.mix"), t.write + "/expandmd02.mix");
    CHECK(read_file(host("expandmd02.mix")) == "write expandmd02");
    // Installation only.
    CHECK_PATH(host("expandmd03.mix"), t.install + "/expandmd03.mix");
    // A mod-only MIX name is found even with no installation twin.
    CHECK_PATH(host("expandmo97.mix"), t.mod + "/expandmo97.mix");
}

void test_case_insensitive(const Tree &t)
{
    // Asked in another case than on disk, at every layer and every component.
    CHECK_PATH(host("RULES.INI"), t.mod + "/rules.ini");
    CHECK_PATH(host("Ra2.MiX"), t.install + "/ra2.mix");
    CHECK_PATH(host("Art.Ini"), t.write + "/art.ini");
    CHECK_PATH(host("EXPANDMD01.MIX"), t.mod + "/EXPANDMD01.MIX");
    CHECK_PATH(host("STRINGS/ra2md.csf"), t.mod + "/STRINGS/RA2MD.CSF");
    CHECK_PATH(host("MAPS/Shared.Map"), t.mod + "/maps/Shared.MAP");
    CHECK_PATH(host("DATA/Sub/Deep.INI"), t.install + "/data/sub/deep.ini");
}

void test_missing(const Tree &t)
{
    CHECK_PATH(host("missing.ini"), t.install + "/missing.ini");
    CHECK(ra2port::host_path_missing() == 2);          // the last component is missing
    CHECK_PATH(host("no_dir/x.ini"), t.install + "/no_dir/x.ini");
    CHECK(ra2port::host_path_missing() == 3);          // a folder on the way is missing
    CHECK_PATH(host("maps/nofile.map"), t.install + "/maps/nofile.map");
    CHECK(ra2port::host_path_missing() == 2);
    CHECK_PATH(host("data/sub/nofile.ini"), t.install + "/data/sub/nofile.ini");
    CHECK(ra2port::host_path_missing() == 2);
    // The write folder lacks the folder too: the installation's miss stands.
    CHECK_PATH(host("saved/absent.sav"), t.install + "/saved/absent.sav");
    CHECK(ra2port::host_path_missing() == 3);
    // A hit clears it.
    CHECK_PATH(host("rules.ini"), t.mod + "/rules.ini");
    CHECK(ra2port::host_path_missing() == 0);
}

void test_layer_dirs(const Tree &t)
{
    auto dirs = [](const std::string &p) { return ra2port::layer_dirs(p); };
    CHECK((dirs(t.install) == std::vector<std::string>{t.mod, t.write, t.install}));
    // The mod's twin of a folder, then the write folder's, then the installation's.
    CHECK((dirs(t.install + "/maps") == std::vector<std::string>{t.mod + "/maps", t.write + "/maps", t.install + "/maps"}));
    // The mod's folder is STRINGS on disk; the resolved twin keeps its spelling.
    CHECK((dirs(t.install + "/strings") == std::vector<std::string>{t.mod + "/STRINGS", t.install + "/strings"}));
    // No twins: the installation's folder alone.
    CHECK((dirs(t.install + "/data") == std::vector<std::string>{t.install + "/data"}));
    // A folder only the write folder has.
    CHECK((dirs(t.write + "/saved") == std::vector<std::string>{t.write + "/saved"}));
    // A folder only the mod has (the installation's twin does not exist at all).
    CHECK((dirs(t.install + "/newdir") == std::vector<std::string>{t.mod + "/newdir"}));
    // Outside every layer: unchanged.
    CHECK((dirs("/tmp") == std::vector<std::string>{"/tmp"}));
}

void test_merged_listing(const Tree &t)
{
    // The installation's folder listing merges the mod's and the write folder's:
    // one name per spelling, the first layer's spelling winning.
    auto root = merged_listing(t.install);
    CHECK(root.count("rules.ini") == 1);
    CHECK(root["expandmd01.mix"] == "EXPANDMD01.MIX");      // the mod's spelling, not the write folder's
    CHECK(root["expandmd02.mix"] == "expandmd02.mix");      // the write folder's twin wins the name over the installation
    CHECK(root["expandmd03.mix"] == "expandmd03.mix");
    CHECK(root["only-mod.ini"] == "only-mod.ini");          // listed though the installation lacks it
    CHECK(root.count("ra2.mix") == 1);

    auto maps = merged_listing(t.install + "/maps");
    CHECK(maps["shared.map"] == "Shared.MAP");              // mod > write > installation
    CHECK(maps["a.map"] == "a.map");
    CHECK(maps["b.map"] == "b.map");
    CHECK(maps["c.map"] == "c.map");

    auto strings = merged_listing(t.install + "/strings");
    CHECK(strings["ra2md.csf"] == "RA2MD.CSF");            // from mod/STRINGS
}

void test_write_overlay(const Tree &t)
{
    // A write over a file the mod provides goes to the write folder, never the mod.
    CHECK_PATH(host_write("rules.ini"), t.write + "/rules.ini");
    CHECK(read_file(t.mod + "/rules.ini") == "mod rules");
    // A new file, and a new nested path whose folders are created below the write folder.
    // host_path_write resolves the target; the caller then creates the file there.
    CHECK_PATH(host_write("newfile.ini"), t.write + "/newfile.ini");
    CHECK_PATH(host_write("fresh/sub/new.ini"), t.write + "/fresh/sub/new.ini");
    struct stat st;
    CHECK(stat((t.write + "/fresh/sub").c_str(), &st) == 0 && S_ISDIR(st.st_mode));
    write_file(t.write + "/newfile.ini", "written");
    write_file(t.write + "/fresh/sub/new.ini", "written deep");
    // The read after the write sees it (the write folder is ahead of the installation).
    CHECK_PATH(host("newfile.ini"), t.write + "/newfile.ini");
    CHECK_PATH(host("fresh/sub/new.ini"), t.write + "/fresh/sub/new.ini");
    CHECK(read_file(host("fresh/sub/new.ini")) == "written deep");
    // Nothing was created in the mod folder.
    CHECK(stat((t.mod + "/newfile.ini").c_str(), &st) != 0);
    CHECK(stat((t.mod + "/fresh").c_str(), &st) != 0);
}

}  // namespace

// The mod's [Renames] (Mental Omega's EXPANDMD##.MIX=EXPANDMO##.MIX): a read of
// a mapped name goes to the mapped name in the same layers. The write overlay
// follows it too (host_path_write resolves through host_path), which is the
// reference's semantics: a mod that renames a file it writes owns that choice.
void test_renames(const Tree &t)
{
    ra2port::set_data_dir(t.install.c_str());
    ra2port::set_mod_dir(t.mod.c_str());
    ra2port::set_write_dir(t.write.c_str());
    // A fresh mod folder: the resolver caches directory listings, and a file
    // made behind its back is not in a cached one.
    std::string mod = t.mod + "-renames";
    write_file(mod + "/EXPANDMO00.MIX", "mo archive");
    ra2port::set_mod_dir(mod.c_str());
    ra2port::set_mod_renames({});
    CHECK_PATH(host("EXPANDMD00.MIX"), t.install + "/EXPANDMD00.MIX");
    ra2port::set_mod_renames({{"EXPANDMD##.MIX", "EXPANDMO##.MIX"},
                              {"RULESMD.INI", "RULESMO.INI"}});
    char const *renamed_rules = ra2port_mod_rename("RULESMD.INI");
    CHECK(renamed_rules && std::string(renamed_rules) == "RULESMO.INI");
    CHECK(ra2port_mod_rename("DATA/RULESMD.INI") == nullptr);
    CHECK(ra2port_mod_rename("RULESMO.INI") == nullptr);
    CHECK_PATH(host("EXPANDMD00.MIX"), mod + "/EXPANDMO00.MIX");
    CHECK(read_file(host("EXPANDMD00.MIX")) == "mo archive");
    CHECK_PATH(host_write("EXPANDMD00.MIX"), t.write + "/EXPANDMO00.MIX");
    ra2port::set_mod_renames({});
    ra2port::set_mod_dir(t.mod.c_str());
}

void test_source_preferences()
{
    ra2port::set_mod_sources({{"score.bik", "custom.mix"},
                              {"score.bik", "second.mix"}});
    const char *archive = nullptr;
    CHECK(ra2port_mod_source("SCORE.BIK", 0, &archive));
    CHECK(archive && std::string(archive) == "custom.mix");
    CHECK(ra2port_mod_source("score.bik", 0, &archive));
    CHECK(archive && std::string(archive) == "custom.mix");
    CHECK(ra2port_mod_source("score.bik", 1, &archive));
    CHECK(archive && std::string(archive) == "second.mix");
    CHECK(!ra2port_mod_source("score.bik", 2, &archive));
    CHECK(!ra2port_mod_source("unlisted.bik", 0, &archive));
    ra2port::set_mod_sources({{"next.bik", "next-profile.mix"}});
    CHECK(!ra2port_mod_source("score.bik", 0, &archive));
    CHECK(ra2port_mod_source("next.bik", 0, &archive));
    CHECK(archive && std::string(archive) == "next-profile.mix");
    ra2port::set_mod_sources(std::vector<std::pair<std::string, std::string>>{});
}

extern "C" const char *ra2port_scenario_overlay(const char *, const char *, int, int);
extern "C" const char *ra2port_game_mode_spawn_option(const char *);
extern "C" void ra2port_set_crash_note(const char *, const char *);
extern "C" const char *ra2port_crash_note(void);

void test_crash_note()
{
    ra2port_set_crash_note("Logic::AI object", "YMIN");
    CHECK(std::string(ra2port_crash_note()) == "Logic::AI object (YMIN)");
    ra2port_set_crash_note("Logic::AI map", nullptr);
    CHECK(std::string(ra2port_crash_note()) == "Logic::AI map");
    std::string long_detail(240, 'x');
    ra2port_set_crash_note("phase", long_detail.c_str());
    CHECK(std::strlen(ra2port_crash_note()) == 191);
    CHECK(std::string(ra2port_crash_note()).compare(0, 7, "phase (") == 0);
}

void test_scenario_settings(Tree const &t)
{
    write_file(t.mod + "/mod.ini", "[Game Modes]\nGameOptionsIni=client.ini\nMapsIni=list.ini\nCodeDir=maps\n");
    write_file(t.mod + "/list.ini", "[MultiMaps]\n0=maps/b\n[maps/b]\nGameModes=Naval\n[Naval]\nCustomIniPath=maps/sea.ini\n"
               "ForcedSpawnIniOptions=NavalForcedSpawnIniOptions\n[NavalForcedSpawnIniOptions]\nGameMode=4\n");
    write_file(t.mod + "/maps/sea.ini", "[General]\nNavalTest=yes\n");
    write_file(t.mod + "/client.ini", "[SkirmishLobby]\nCheckBoxes=teams\n[teams]\n"
               "CustomIniPath=absent.ini\nSpawnIniOption=AlliesAllowed\nChecked=true\n");
    const char data[] = "[Basic]\nName=test\n";
    auto merge = [&]() {
        const char *out = ra2port_scenario_overlay("maps/b.map", data, sizeof(data) - 1, 1);
        CHECK(out != nullptr);
        return out ? read_file(host(out)) : std::string();
    };
    ra2port::set_game_mode_choice("All Maps", "");
    std::string result = merge();
    CHECK(result.find("NavalTest=yes") != std::string::npos);
    CHECK(result.find("AlliesAllowed=yes") != std::string::npos);
    ra2port::set_game_mode_choice("Naval", "teams=0");
    CHECK(merge().find("AlliesAllowed=no") != std::string::npos);
    const char *forced_game_mode = ra2port_game_mode_spawn_option("GameMode");
    CHECK(forced_game_mode && std::string(forced_game_mode) == "4");
    write_file(t.mod + "/absent.ini", "[MultiplayerDialogSettings]\nAlliesAllowed=no\n");
    ra2port::set_game_mode_choice("Naval", "teams=1");
    CHECK(merge().find("AlliesAllowed=no") != std::string::npos);
    write_file(t.mod + "/SpawnMap.INI", "bundled client map");
    CHECK(merge().find("NavalTest=yes") != std::string::npos);
    CHECK(read_file(t.mod + "/SpawnMap.INI") == "bundled client map");
    CHECK(read_file(t.write + "/ra2spawn.ini").find("NavalTest=yes") != std::string::npos);
    CHECK(!ra2port_scenario_overlay("RA2SPAWN.INI", data, sizeof(data) - 1, 1));
    ra2port::set_game_mode_choice("none", "");
    CHECK(ra2port_game_mode_spawn_option("GameMode") == nullptr);
}

int main()
{
    Tree t;
    if (!build_tree(t)) {
        std::fprintf(stderr, "mod asset precedence: cannot make a scratch tree\n");
        return 1;
    }
    test_read_precedence(t);
    test_mix_archive_precedence(t);
    test_case_insensitive(t);
    test_missing(t);
    test_layer_dirs(t);
    test_merged_listing(t);
    test_write_overlay(t);
    test_renames(t);
    test_source_preferences();
    test_scenario_settings(t);
    test_crash_note();
    remove_tree(t.root);
    if (failures) {
        std::fprintf(stderr, "mod asset precedence: %d check(s) failed\n", failures);
        return 1;
    }
    std::printf("mod asset precedence: all checks passed\n");
    return 0;
}
