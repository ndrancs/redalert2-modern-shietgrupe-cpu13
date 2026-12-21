// SPDX-License-Identifier: GPL-3.0-or-later
// Host regression test for port/src/mod_resources.cpp (the pure mod resource
// remapping: [Renames], [Sources], [Strings] and the bounded CSF reader).
//
//   g++ -std=c++17 -Wall -Wextra -I port/include
//       tests/mod_resources_test.cpp port/src/mod_resources.cpp
//       -o /tmp/mod_resources_test
//   /tmp/mod_resources_test
#include "ra2port/mod_resources.hpp"

#include <cstdint>
#include <cstdio>
#include <string>
#include <utility>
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
#define CHECK_STR(got, want)                                                              \
    do {                                                                                 \
        std::string g = (got), w = (want);                                                 \
        if (g != w) {                                                                     \
            std::fprintf(stderr, "FAIL %s:%d: %s == %s\n", __FILE__, __LINE__, g.c_str(), \
                         w.c_str());                                                      \
            ++failures;                                                                  \
        }                                                                                \
    } while (0)
#define CHECK_NAMES(got, ...) CHECK((got) == (std::vector<std::string>{__VA_ARGS__}))

using namespace ra2port::modres;

// ---------------------------------------------------------------------------
// [Renames]
// ---------------------------------------------------------------------------

void test_renames()
{
    RenameTable table;
    std::string why;
    CHECK(add_renames_ini("[Renames]\nEXPANDMD01.MIX=EXPANDMO01.MIX\nRULESMD.INI=RULESMO.INI\n", table, &why));
    CHECK(table.size() == 2);
    CHECK_STR(table.apply("expandmd01.mix"), "EXPANDMO01.MIX");   // matched in any case, the table's spelling returned
    CHECK_STR(table.apply("EXPANDMD01.MIX"), "EXPANDMO01.MIX");
    CHECK_STR(table.apply("RulesMD.ini"), "RULESMO.INI");
    CHECK_STR(table.apply("expandmd02.mix"), "expandmd02.mix");   // a miss keeps the name
    CHECK_STR(table.apply(""), "");
    // A path is never renamed: the engine's directory part stays out of the table.
    CHECK_STR(table.apply("Data/RULESMD.INI"), "Data/RULESMD.INI");
    CHECK_STR(table.apply("C:\\RA2\\RULESMD.INI"), "C:\\RA2\\RULESMD.INI");
}

// '#' is one digit of the name, copied into the target (Mental Omega's
// EXPANDMD##.MIX=EXPANDMO##.MIX): an exact-name table would never match.
void test_rename_patterns()
{
    RenameTable table;
    CHECK(table.add("EXPANDMD##.MIX", "EXPANDMO##.MIX"));
    CHECK_STR(table.apply("EXPANDMD00.MIX"), "EXPANDMO00.MIX");
    CHECK_STR(table.apply("expandmd97.mix"), "EXPANDMO97.MIX");
    CHECK_STR(table.apply("EXPANDMD7.MIX"), "EXPANDMD7.MIX");     // the pattern needs two digits
    CHECK_STR(table.apply("EXPANDMDXY.MIX"), "EXPANDMDXY.MIX");   // not digits
    CHECK_STR(table.apply("EXPANDMD11.INI"), "EXPANDMD11.INI");   // the whole name matches
    // Patterns chain, the digits following the name.
    RenameTable chain;
    CHECK(chain.add("A#.TXT", "B#.TXT"));
    CHECK(chain.add("B#.TXT", "C#.TXT"));
    CHECK_STR(chain.apply("A5.TXT"), "C5.TXT");
    // A pattern cycle is not applied.
    RenameTable cycle;
    CHECK(cycle.add("X#.DAT", "Y#.DAT"));
    CHECK(cycle.add("Y#.DAT", "X#.DAT"));
    CHECK_STR(cycle.apply("X1.DAT"), "X1.DAT");
}

void test_rename_chains_and_cycles(){
    RenameTable chain;
    CHECK(chain.add("A.INI", "B.INI"));
    CHECK(chain.add("b.ini", "C.INI"));
    CHECK_STR(chain.apply("a.ini"), "C.INI");

    // Exactly kMaxRenameHops renames are followed, one more is refused entirely.
    RenameTable eight;
    for (size_t i = 0; i < kMaxRenameHops; ++i) CHECK(eight.add("n" + std::to_string(i), "n" + std::to_string(i + 1)));
    CHECK_STR(eight.apply("n0"), "n" + std::to_string(kMaxRenameHops));
    RenameTable nine;
    for (size_t i = 0; i <= kMaxRenameHops; ++i) CHECK(nine.add("n" + std::to_string(i), "n" + std::to_string(i + 1)));
    CHECK_STR(nine.apply("n0"), "n0");

    // A cycle is not applied: the name comes back unchanged.
    RenameTable cycle;
    CHECK(cycle.add("a", "b"));
    CHECK(cycle.add("b", "a"));
    CHECK_STR(cycle.apply("a"), "a");
    CHECK_STR(cycle.apply("b"), "b");
    RenameTable three_cycle;
    CHECK(three_cycle.add("a", "b"));
    CHECK(three_cycle.add("b", "c"));
    CHECK(three_cycle.add("c", "a"));
    CHECK_STR(three_cycle.apply("a"), "a");
}

void test_rename_precedence()
{
    // Mod root first, then the game root: the mod's mapping wins.
    RenameTable table;
    CHECK(add_renames_ini("[Renames]\nEXPANDMD01.MIX=EXPANDMO01.MIX\n", table));
    CHECK(add_renames_ini("[Renames]\nEXPANDMD01.MIX=OTHER.MIX\nEXPANDMD02.MIX=EXPANDMO02.MIX\n", table));
    CHECK(table.size() == 2);
    CHECK_STR(table.apply("expandmd01.mix"), "EXPANDMO01.MIX");
    CHECK_STR(table.apply("expandmd02.mix"), "EXPANDMO02.MIX");
}

void test_discover_numbered_mod_archives()
{
    auto aliases = discover_numbered_mix_renames({"expandmo94.mix", "EXPANDMO95.MIX", "themo.mix",
                                                   "EXPANDMD96.MIX", "../EXPANDMO97.MIX"});
    CHECK(aliases.size() == 2);
    RenameTable table;
    CHECK(add_renames_ini("[Renames]\nEXPANDMD94.MIX=EXPLICIT94.MIX\n", table));
    for (auto const &alias : aliases) CHECK(table.add(alias.from, alias.to));
    CHECK_STR(table.apply("EXPANDMD94.MIX"), "EXPLICIT94.MIX");
    CHECK_STR(table.apply("expandmd95.mix"), "EXPANDMO95.MIX");
    CHECK_STR(table.apply("EXPANDMD96.MIX"), "EXPANDMD96.MIX");
    // Ambiguous matching archive families are not guessed.
    auto ambiguous = discover_numbered_mix_renames({"EXPANDMO01.MIX", "EXPANDXY01.MIX"});
    CHECK(ambiguous.empty());
    // Inference is per profile input and does not leak into the next selection.
    auto next_profile = discover_numbered_mix_renames({"EXPANDXY02.MIX"});
    CHECK(next_profile.size() == 1 && next_profile[0].to == "EXPANDXY02.MIX");
}

void test_rename_hostile()
{
    RenameTable table;
    std::string why;
    // Separators, drives, dot names, controls, empties and over-long names are refused.
    CHECK(!table.add("dir/FILE.INI", "X.INI", &why));
    CHECK(!table.add("FILE.INI", "dir\\X.INI", &why));
    CHECK(!table.add("C:FILE.INI", "X.INI", &why));
    CHECK(!table.add("..", "X.INI", &why));
    CHECK(!table.add(".", "X.INI", &why));
    CHECK(!table.add("", "X.INI", &why));
    CHECK(!table.add("A\nB", "X.INI", &why));
    CHECK(!table.add("FILE.INI", "", &why));
    CHECK(!table.add(std::string(kMaxNameLength + 1, 'a'), "X.INI", &why));
    CHECK(table.empty());
    CHECK(why.find("not a plain file name") != std::string::npos);
    // A NUL inside a std::string is refused too.
    CHECK(!table.add(std::string("A\0B", 3), "X.INI", &why));
    // The bound.
    for (size_t i = 0; i < kMaxRenameEntries; ++i) CHECK(table.add("f" + std::to_string(i), "t" + std::to_string(i)));
    CHECK(table.size() == kMaxRenameEntries);
    CHECK(!table.add("one-too-many", "X.INI", &why));
    CHECK(why.find("full") != std::string::npos);
}

void test_renames_ini_edges()
{
    RenameTable table;
    std::string why;
    // BOM, CRLF, comments, another section, a malformed line and an empty value.
    CHECK(add_renames_ini("\xEF\xBB\xBF; comment\r\n[other]\r\nA=X\r\n  [ ReNames ]  \r\n"
                          "EXPANDMD01.MIX=EXPANDMO01.MIX\r\nno-equals\r\nEMPTY=\r\n",
                          table, &why));
    CHECK(table.size() == 1);
    CHECK_STR(table.apply("expandmd01.mix"), "EXPANDMO01.MIX");
    // Section names are matched in any case, keys and values are trimmed.
    RenameTable trimmed;
    CHECK(add_renames_ini("[RENAMES]\n  A.INI  =  B.INI  \n", trimmed));
    CHECK_STR(trimmed.apply("a.ini"), "B.INI");
}

// ---------------------------------------------------------------------------
// [Sources]
// ---------------------------------------------------------------------------

void test_sources()
{
    SourceTable table;
    std::string why;
    CHECK(add_sources_ini("[Sources]\nRA2TS_L.BIK=expandmo96.mix\nfoo.mix=TOPO.MIX, second.mix\n"
                          "foo.mix=topo.mix\n",
                          table, &why));
    CHECK_NAMES(table.archives("ra2ts_l.bik"), "expandmo96.mix");
    // Preference order kept, duplicates (any case) dropped.
    CHECK_NAMES(table.archives("FOO.MIX"), "TOPO.MIX", "second.mix");
    CHECK(table.archives("not-listed.mix").empty());

    // Missing archives are dropped with a reason, the rest keep their order.
    std::vector<std::string> skipped;
    auto available = [](const std::string &name) { return name == "second.mix"; };
    CHECK_NAMES(table.order("foo.mix", available, &skipped), "second.mix");
    CHECK_NAMES(skipped, "TOPO.MIX (missing)");
    // Without a predicate every named archive is kept.
    CHECK_NAMES(table.order("foo.mix", nullptr), "TOPO.MIX", "second.mix");
    CHECK(table.order("not-listed.mix", available).empty());
}

void test_sources_hostile()
{
    SourceTable table;
    std::string why;
    CHECK(!table.add("file.mix", "../escape.mix", &why));
    CHECK(!table.add("dir/file.mix", "a.mix", &why));
    CHECK(!table.add("file.mix", "C:archive.mix", &why));
    CHECK(table.empty());
    CHECK(why.find("not a plain file name") != std::string::npos);
    // One file's list is bounded.
    for (size_t i = 0; i < kMaxSourceList; ++i) CHECK(table.add("one.mix", "a" + std::to_string(i) + ".mix"));
    CHECK(table.archives("one.mix").size() == kMaxSourceList);
    CHECK(!table.add("one.mix", "one-too-many.mix", &why));
    CHECK(why.find("too many archives") != std::string::npos);
    // A duplicate at the bound is still accepted (it adds nothing).
    CHECK(table.add("one.mix", "A0.MIX"));
}

// ---------------------------------------------------------------------------
// [Strings] and CSF
// ---------------------------------------------------------------------------

void put32(std::string &s, uint32_t v)
{
    for (int i = 0; i < 4; ++i) s.push_back((char)((v >> (8 * i)) & 0xFF));
}

struct CsfLabel {
    std::string name;
    std::vector<std::u16string> values;
    bool extra = false;
};

std::string make_csf(const std::vector<CsfLabel> &labels)
{
    std::string s;
    uint32_t values = 0;
    for (const CsfLabel &l : labels) values += (uint32_t)l.values.size();
    put32(s, 0x43534620u);   // "CSF "
    put32(s, 3);            // version
    put32(s, (uint32_t)labels.size());
    put32(s, values);
    put32(s, 0);            // unused
    put32(s, 0);            // language: US
    for (const CsfLabel &l : labels) {
        put32(s, 0x4C424C20u);   // " LBL"
        put32(s, (uint32_t)l.values.size());
        put32(s, (uint32_t)l.name.size());
        s += l.name;
        for (const std::u16string &v : l.values) {
            put32(s, l.extra ? 0x53545257u : 0x53545220u);   // "WRTS" or " RTS"
            put32(s, (uint32_t)v.size());
            for (char16_t u : v) {
                uint16_t stored = (uint16_t)(u ^ 0xFFFF);   // the game stores ~unit
                s.push_back((char)(stored & 0xFF));
                s.push_back((char)(stored >> 8));
            }
            if (l.extra) {
                std::string x = "extra";
                put32(s, (uint32_t)x.size());
                s += x;
            }
        }
    }
    return s;
}

void test_strings()
{
    StringTable base;
    std::string why;
    CHECK(parse_csf(make_csf({{"GUI:MainMenu", {u"Main Menu"}},
                              {"TXT_A", {u"base A"}},
                              {"TXT_DUP", {u"first", u"second"}}}),
                    base, &why));
    CHECK(base.size() == 3);
    CHECK_STR(*base.find("gui:mainmenu"), "Main Menu");   // labels matched in any case
    CHECK(base.find("missing") == nullptr);
    // The game's LoadString reads a label's first value.
    CHECK_STR(*base.find("TXT_DUP"), "first");

    // A mod's CSF replaces the base's entry of the same label and adds its own.
    StringTable mod;
    CHECK(parse_csf(make_csf({{"GUI:MainMenu", {u""}}, {"TXT_B", {u"mod B"}}}), mod, &why));
    CHECK(base.apply(mod, &why));
    CHECK(base.find("GUI:MainMenu") != nullptr && base.find("GUI:MainMenu")->empty());   // an empty text is kept
    CHECK_STR(*base.find("TXT_A"), "base A");
    CHECK_STR(*base.find("TXT_B"), "mod B");

    // [Strings] overrides the CSF last.
    CHECK(add_strings_ini("[Strings]\nGUI:MainMenu=Menu\nTXT_A=override A\n", base, &why));
    CHECK_STR(*base.find("GUI:MainMenu"), "Menu");
    CHECK_STR(*base.find("TXT_A"), "override A");
}

void test_csf_edges()
{
    StringTable table;
    std::string why;
    // WRTS values carry an extra ASCII value after the wide one.
    CHECK(parse_csf(make_csf({{"TXT_EXTRA", {u"wide"}, true}}), table, &why));
    CHECK_STR(*table.find("TXT_EXTRA"), "wide");
    // Surrogate pairs and accents become UTF-8.
    StringTable wide;
    CHECK(parse_csf(make_csf({{"TXT_WIDE", {u"\u00e9"}, }, {"TXT_EMOJI", {u"\U0001F600"}}}), wide, &why));
    CHECK_STR(*wide.find("TXT_WIDE"), "\xC3\xA9");
    CHECK_STR(*wide.find("TXT_EMOJI"), "\xF0\x9F\x98\x80");
    // A NUL ends the text, as the game's decoder does.
    StringTable nul;
    CHECK(parse_csf(make_csf({{"TXT_NUL", {std::u16string(u"ab\0cd", 5)}}}), nul, &why));
    CHECK_STR(*nul.find("TXT_NUL"), "ab");
}

void test_csf_malformed()
{
    StringTable table;
    std::string why;
    auto reject = [&](const std::string &data) {
        why.clear();
        table.clear();
        bool ok = parse_csf(data, table, &why);
        CHECK(!ok);
        CHECK(!why.empty());
        CHECK(table.size() == 0);
    };
    std::string good = make_csf({{"TXT_A", {u"base A"}}});
    reject("");                                    // empty
    reject("short");                               // truncated header
    reject(std::string(24, '\0'));                  // bad signature
    reject(good.substr(0, good.size() - 1));        // truncated text
    reject(good.substr(0, 26));                     // truncated label
    std::string bad_sig = good;
    bad_sig[24] = 'X';                              // label signature
    reject(bad_sig);
    std::string bad_value = good;
    bad_value[24 + 12 + std::string("TXT_A").size()] = 'X';   // value signature
    reject(bad_value);
    std::string huge = good;
    for (int i = 0; i < 4; ++i) huge[8 + i] = (char)0xFF;   // labels = 0xFFFFFFFF
    reject(huge);
    // An over-long text is refused by the table's bound.
    StringTable small;
    CHECK(!small.set("L", std::string(kMaxStringText + 1, 'x'), &why));
    CHECK(!small.set(std::string(kMaxStringLabel + 1, 'a'), "x", &why));
    CHECK(!small.set("", "x", &why));
    CHECK(small.size() == 0);
}

void test_string_bounds()
{
    StringTable table;
    std::string why;
    for (size_t i = 0; i < kMaxStringEntries; ++i) CHECK(table.set("L" + std::to_string(i), "x"));
    CHECK(table.size() == kMaxStringEntries);
    CHECK(!table.set("one-too-many", "x", &why));
    CHECK(why.find("full") != std::string::npos);
    // An override at the bound still works (it replaces, not adds).
    CHECK(table.set("l0", "y"));
    CHECK_STR(*table.find("L0"), "y");
    // An all-or-nothing merge: a failing table leaves the target unchanged.
    StringTable target;
    CHECK(target.set("A", "a"));
    StringTable over;
    CHECK(over.set("A", "new a"));
    CHECK(over.set("B", std::string(kMaxStringText, 'b')));
    CHECK(target.apply(over));
    StringTable full;
    for (size_t i = 0; i < kMaxStringEntries; ++i) full.set("F" + std::to_string(i), "x");
    StringTable one_more;
    CHECK(one_more.set("NEW", "x"));
    CHECK(!full.apply(one_more, &why));
    CHECK(full.size() == kMaxStringEntries);
    CHECK(full.find("NEW") == nullptr);
}

void test_utf8_to_utf16()
{
    std::u16string out;
    std::string why;
    CHECK(utf8_to_utf16(std::string("A\xC3\xA9\xF0\x9F\x98\x80"), out, &why));
    CHECK(out.size() == 4);
    CHECK(out[0] == 0x0041 && out[1] == 0x00E9 && out[2] == 0xD83D && out[3] == 0xDE00);
    std::u16string kept = out;
    why.clear();
    CHECK(!utf8_to_utf16(std::string("bad\xC0\xAF", 5), out, &why));
    CHECK(!why.empty() && out == kept);
    StringTable table;
    CHECK(!table.set("TXT_BAD_UTF8", std::string("bad\xC0\xAF", 5), &why));
    CHECK(table.find("TXT_BAD_UTF8") == nullptr);
}

}  // namespace

int main()
{
    test_renames();
    test_rename_patterns();
    test_rename_chains_and_cycles();
    test_rename_precedence();
    test_discover_numbered_mod_archives();
    test_rename_hostile();
    test_renames_ini_edges();
    test_sources();
    test_sources_hostile();
    test_strings();
    test_csf_edges();
    test_csf_malformed();
    test_string_bounds();
    test_utf8_to_utf16();
    if (failures) {
        std::fprintf(stderr, "mod resources: %d check(s) failed\n", failures);
        return 1;
    }
    std::printf("mod resources: all checks passed\n");
    return 0;
}
