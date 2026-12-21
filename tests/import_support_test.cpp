// SPDX-License-Identifier: GPL-3.0-or-later
// Host regression test for platform/sdl/import_support.hpp: the Android SAF import's
// source check (the staging folder is allowed, GameData and the app's own folders are
// not) and the staged -> live swap (the imported files survive a failed swap and an
// interrupted one is recovered). Compiled and run by CI with the runner's g++.
#include "../platform/sdl/import_support.hpp"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>

namespace fs = std::filesystem;

static int failures = 0;
#define CHECK(condition)                                                                 \
    do {                                                                                 \
        if (!(condition)) {                                                              \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition);     \
            ++failures;                                                                  \
        }                                                                                \
    } while (0)

static void write_file(const fs::path &path, const std::string &text)
{
    std::ofstream(path) << text;
}

static std::string read_file(const fs::path &path)
{
    std::ifstream in(path);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

int main()
{
    fs::path root = fs::temp_directory_path() / "ra2_import_support_test";
    fs::remove_all(root);
    fs::create_directories(root / "support" / "ImportSource" / "nested");
    fs::create_directories(root / "support" / "GameData");
    fs::create_directories(root / "support" / "Game");
    fs::create_directories(root / "install");
    const std::string support = (root / "support").generic_string();
    const std::string saf = (root / "support" / "ImportSource").generic_string();

    // The source check: outside always; inside only the SAF staging folder.
    CHECK(import_support::source_allowed((root / "install").generic_string(), support, saf));
    CHECK(import_support::source_allowed(saf, support, saf));
    CHECK(import_support::source_allowed(saf + "/nested", support, saf));
    CHECK(!import_support::source_allowed((root / "support" / "GameData").generic_string(), support, saf));
    CHECK(!import_support::source_allowed((root / "support" / "Game").generic_string(), support, saf));
    CHECK(!import_support::source_allowed(support, support, saf));
    CHECK(!import_support::source_allowed(root.generic_string(), support, saf));
    CHECK(!import_support::source_allowed(saf + "Other", support, saf));   // a prefix, not a child

    // A successful swap replaces the old files.
    fs::path dir = root / "data", staging = root / "data.importing", previous = root / "data.previous";
    fs::create_directories(dir);
    fs::create_directories(staging);
    write_file(dir / "old.txt", "old");
    write_file(staging / "new.txt", "new");
    CHECK(import_support::swap_in(dir.generic_string(), staging.generic_string(), previous.generic_string()).empty());
    CHECK(read_file(dir / "new.txt") == "new");
    CHECK(!fs::exists(dir / "old.txt"));
    CHECK(!fs::exists(previous));

    // A failed swap keeps the old files.
    fs::create_directories(dir);
    write_file(dir / "keep.txt", "keep");
    CHECK(!import_support::swap_in(dir.generic_string(), (root / "missing").generic_string(), previous.generic_string()).empty());
    CHECK(read_file(dir / "keep.txt") == "keep");

    // The first import has no old folder.
    fs::path first = root / "first", first_staging = root / "first.importing", first_previous = root / "first.previous";
    fs::create_directories(first_staging);
    write_file(first_staging / "a.txt", "a");
    CHECK(import_support::swap_in(first.generic_string(), first_staging.generic_string(), first_previous.generic_string()).empty());
    CHECK(read_file(first / "a.txt") == "a");

    // An import interrupted between its renames: previous is the only copy and comes back.
    fs::path interrupted = root / "interrupted", interrupted_previous = root / "interrupted.previous";
    fs::create_directories(interrupted_previous);
    write_file(interrupted_previous / "saved.txt", "saved");
    import_support::recover(interrupted.generic_string(), interrupted_previous.generic_string());
    CHECK(read_file(interrupted / "saved.txt") == "saved");
    CHECK(!fs::exists(interrupted_previous));

    // A stale previous (the swap had completed) is removed, the live files stay.
    fs::create_directories(interrupted_previous);
    write_file(interrupted_previous / "stale.txt", "stale");
    import_support::recover(interrupted.generic_string(), interrupted_previous.generic_string());
    CHECK(read_file(interrupted / "saved.txt") == "saved");
    CHECK(!fs::exists(interrupted_previous));

    fs::remove_all(root);
    if (failures) {
        std::fprintf(stderr, "%d import_support check(s) failed\n", failures);
        return 1;
    }
    std::printf("import_support: all checks passed\n");
    return 0;
}
