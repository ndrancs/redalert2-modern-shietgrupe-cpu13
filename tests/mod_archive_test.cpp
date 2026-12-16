// SPDX-License-Identifier: GPL-3.0-or-later
// Host regression test for platform/sdl/mod_archive.hpp (the mod import's
// safety budget). CI compiles it with g++.
#include "mod_archive.hpp"

#include <cstdio>
#include <string>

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

// A real mod entry fits, and the totals add up.
void test_fits()
{
    ArchiveBudget b;
    std::string why;
    CHECK(b.add("rules.ini", 1000, 8000, why));
    CHECK(b.add("art/rules.ini", 500, 2000, why));
    CHECK(b.entries == 2 && b.total == 10000);
    CHECK(why.empty());
}

// Each limit stops the archive with its own reason.
void test_limits()
{
    std::string why;
    {
        ArchiveBudget b;
        b.limits.max_entries = 2;
        CHECK(b.add("a", 1, 1, why));
        CHECK(b.add("b", 1, 1, why));
        CHECK(!b.add("c", 1, 1, why));
        CHECK(why.find("too many entries") != std::string::npos);
    }
    {
        ArchiveBudget b;
        b.limits.max_entry = 100;
        CHECK(!b.add("big", 100, 101, why));
        CHECK(why.find("too large") != std::string::npos);
        CHECK(b.add("exact", 100, 100, why));
    }
    {
        ArchiveBudget b;
        b.limits.max_ratio = 10;
        b.limits.ratio_slack = 0;
        CHECK(!b.add("bomb", 10, 101, why));
        CHECK(why.find("expands too much") != std::string::npos);
        CHECK(b.add("ok", 10, 100, why));
    }
    {
        // The slack lets a small entry expand a lot (a text INI of a few KB).
        ArchiveBudget b;
        b.limits.max_ratio = 100;
        b.limits.ratio_slack = 1 << 20;
        CHECK(b.add("small.txt", 10, 200000, why));
    }
    {
        ArchiveBudget b;
        b.limits.max_total = 100;
        CHECK(b.add("a", 1, 60, why));
        CHECK(!b.add("b", 1, 50, why));
        CHECK(why.find("archive is too large") != std::string::npos);
        CHECK(b.total == 60);
    }
    {
        // A total that would wrap is refused, not wrapped.
        ArchiveBudget b;
        b.limits.max_total = ~0ull;
        b.total = ~0ull - 5;
        CHECK(!b.add("a", 1, 10, why));
    }
}

// Paths: empty, too long, or holding a NUL are unusable.
void test_paths()
{
    ArchiveBudget b;
    std::string why;
    CHECK(!b.add("", 1, 1, why));
    CHECK(!b.add(std::string(600, 'a'), 1, 1, why));
    CHECK(!b.add(std::string("a\0b", 3), 1, 1, why));
    CHECK(b.add(std::string(500, 'a'), 1, 1, why));
}

// A second entry of the same path (in any case) would replace the first on the
// phone's filesystem: refused instead.
void test_duplicates()
{
    ArchiveBudget b;
    std::string why;
    CHECK(b.add("Rules.INI", 1, 1, why));
    CHECK(!b.add("rules.ini", 1, 1, why));
    CHECK(why.find("share the path") != std::string::npos);
    CHECK(b.add("rules/rules.ini", 1, 1, why));   // a different path is fine
    CHECK(b.add("mod/", 0, 0, why));              // a folder entry
    CHECK(b.add("mod/a.ini", 1, 1, why));
}

}  // namespace

int main()
{
    test_fits();
    test_limits();
    test_paths();
    test_duplicates();
    if (failures) {
        std::fprintf(stderr, "mod archive: %d check(s) failed\n", failures);
        return 1;
    }
    std::printf("mod archive: all checks passed\n");
    return 0;
}
