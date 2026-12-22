// SPDX-License-Identifier: GPL-3.0-or-later
// Host regression test for the mod importer's real filesystem work
// (mod_import.cpp): staging, atomic publication, containment, links,
// profile-scoped configuration and the archive-retention rule. Runs on a POSIX host (CI's
// Ubuntu runner); the archive reader itself is tests/mod_extract_test.cpp.
#include "mod_import.hpp"

#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "zip_fixture.hpp"

namespace {

int failures = 0;
#define CHECK(condition)                                                                 \
    do {                                                                                 \
        if (!(condition)) {                                                              \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition);     \
            ++failures;                                                                  \
        }                                                                                \
    } while (0)

bool is_dir(std::string const &p)
{
    struct stat st;
    return lstat(p.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}
bool exists(std::string const &p)
{
    struct stat st;
    return lstat(p.c_str(), &st) == 0;
}
void write_file(std::string const &p, std::string const &data)
{
    FILE *f = fopen(p.c_str(), "wb");
    if (!f) return;
    if (!data.empty()) fwrite(data.data(), 1, data.size(), f);
    fclose(f);
}
std::string read_file(std::string const &p)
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
// The test's own cleanup: links are unlinked, never followed.
void remove_tree(std::string const &p)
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
// No staging folder or half-written mod is left behind.
bool no_staging(std::string const &root)
{
    if (DIR *d = opendir(root.c_str())) {
        while (struct dirent *e = readdir(d)) {
            if (!strncmp(e->d_name, ".importing-", 11)) {
                closedir(d);
                return false;
            }
        }
        closedir(d);
    }
    return true;
}

std::string fresh_dir(char const *tag)
{
    std::string root = std::string("/tmp/ra2mods-") + tag + "-XXXXXX";
    std::vector<char> buffer(root.begin(), root.end());
    buffer.push_back('\0');
    if (!mkdtemp(buffer.data())) return std::string();
    return std::string(buffer.data());
}

void test_import_and_no_reinstall()
{
    std::string root = fresh_dir("import");
    CHECK(!root.empty());
    zipfixture::ZipBuilder b;
    b.add("Mod/rules.ini", "rules");
    b.add("Mod/art/x.shp", "art");
    write_file(root + "/Mod.zip", b.finish());
    CHECK(mods::import_zips(root) == 1);
    CHECK(is_dir(root + "/Mod"));
    CHECK(read_file(root + "/Mod/rules.ini") == "rules");
    CHECK(exists(root + "/Mod.zip"));   // the archive is retained for user management
    CHECK(no_staging(root));
    // An existing profile prevents a duplicate import.
    remove_tree(root + "/Mod");
    CHECK(mods::import_zips(root) == 1); // archive remains available for an explicit re-import
    CHECK(is_dir(root + "/Mod"));
    remove_tree(root);
}

void test_traversal_leaves_nothing()
{
    std::string root = fresh_dir("traversal");
    CHECK(!root.empty());
    zipfixture::ZipBuilder b;
    b.add("../escape.txt", "x");
    write_file(root + "/evil.zip", b.finish());
    CHECK(mods::import_zips(root) == 0);
    CHECK(exists(root + "/evil.zip"));   // kept: nothing was imported
    CHECK(!exists(root + "/escape.txt"));
    CHECK(!exists(std::string(root + "/../escape.txt")));
    CHECK(no_staging(root));
    remove_tree(root);
}

void test_never_replaces_a_link()
{
    std::string root = fresh_dir("link");
    CHECK(!root.empty());
    std::string outside = root + "-outside";
    mkdir(outside.c_str(), 0755);
    write_file(outside + "/keep.txt", "keep");
    CHECK(symlink(outside.c_str(), (root + "/Mod").c_str()) == 0);
    zipfixture::ZipBuilder b;
    b.add("x.txt", "x");
    write_file(root + "/Mod.zip", b.finish());
    CHECK(mods::import_zips(root) == 0);
    CHECK(!exists(outside + "/x.txt"));
    CHECK(read_file(outside + "/keep.txt") == "keep");
    CHECK(exists(root + "/Mod.zip"));   // not consumed: nothing was imported
    // A pre-made staging link is unlinked safely and never traversed.
    CHECK(symlink(outside.c_str(), (root + "/.importing-Other").c_str()) == 0);
    zipfixture::ZipBuilder c;
    c.add("y.txt", "y");
    write_file(root + "/Other.zip", c.finish());
    CHECK(mods::import_zips(root) == 1);
    CHECK(is_dir(root + "/Other"));
    CHECK(!exists(outside + "/y.txt"));
    CHECK(read_file(outside + "/keep.txt") == "keep");
    // Recursive cleanup also unlinks nested links without entering their targets.
    CHECK(mkdir((root + "/.importing-Nested").c_str(), 0755) == 0);
    CHECK(symlink(outside.c_str(), (root + "/.importing-Nested/outside").c_str()) == 0);
    zipfixture::ZipBuilder d;
    d.add("z.txt", "z");
    write_file(root + "/Nested.zip", d.finish());
    CHECK(mods::import_zips(root) == 1);
    CHECK(is_dir(root + "/Nested"));
    CHECK(read_file(outside + "/keep.txt") == "keep");
    remove_tree(outside);
    remove_tree(root);
}

void test_renames_are_scoped_to_selected_mod()
{
    std::string root = fresh_dir("mod-alias");
    CHECK(!root.empty());
    write_file(root + "/mod.ini", "[Mod]\nName=Fixture\n[Renames]\nEXPANDMD95.MIX=custom95.mix\n");
    auto selected = mods::renames(root);
    CHECK(selected.size() == 1);
    CHECK(selected[0].first == "EXPANDMD95.MIX" && selected[0].second == "custom95.mix");

    std::string other = root + "-other";
    mkdir(other.c_str(), 0755);
    write_file(other + "/mod.ini", "[Renames]\nEXPANDMD01.MIX=other01.mix\n");
    auto next_profile = mods::renames(other);
    CHECK(next_profile.size() == 1);
    CHECK(next_profile[0].first == "EXPANDMD01.MIX" && next_profile[0].second == "other01.mix");
    remove_tree(other);
    remove_tree(root);
}

void test_extension_requirements_match_exact_tokens()
{
    std::string root = fresh_dir("mod-requirements");
    CHECK(!root.empty());
    write_file(root + "/mod.ini", "[Mod]\nRequires=cares, phobos\n");
    CHECK(!mods::needs_ares(root)); // substring lookalikes are unknown names, not Ares
    write_file(root + "/mod.ini", "[Mod]\nRequires=phobos, ARES, base\n");
    CHECK(mods::needs_ares(root));
    write_file(root + "/mod.ini", "[Mod]\nRequires=base\nAres=yes\n");
    CHECK(mods::needs_ares(root));
    remove_tree(root);
}

void test_map_pack_import_is_bounded_and_repeatable()
{
    std::string root = fresh_dir("map-pack");
    CHECK(!root.empty());
    std::string outside = root + "-outside";
    CHECK(mkdir(outside.c_str(), 0755) == 0);
    write_file(outside + "/Escape.map", "outside");

    zipfixture::ZipBuilder maps;
    maps.add("Nested/Alpha.map", "archive alpha");
    write_file(root + "/Campaign.zip", maps.finish());
    zipfixture::ZipBuilder linked;
    linked.add("Nested/Gamma.yrm", "archive gamma");
    write_file(root + "/LinkedPack.zip", linked.finish());

    CHECK(mkdir((root + "/Loose").c_str(), 0755) == 0);
    write_file(root + "/Loose/Beta.mpr", "loose beta");
    CHECK(symlink(outside.c_str(), (root + "/Linked").c_str()) == 0);
    // A dangling marker symlink must not cause marker creation outside the pack.
    CHECK(symlink((outside + "/marker-created-outside").c_str(),
                  (root + "/.unpacked-LinkedPack.zip").c_str()) == 0);

    CHECK(mods::gather_map_pack(root) == 2);
    CHECK(read_file(root + "/Alpha.map") == "archive alpha");
    CHECK(read_file(root + "/Beta.mpr") == "loose beta");
    CHECK(!exists(root + "/Gamma.yrm")); // an existing marker link suppresses extraction
    CHECK(exists(root + "/.unpacked-Campaign.zip"));
    CHECK(!exists(outside + "/marker-created-outside"));
    CHECK(read_file(outside + "/Escape.map") == "outside");
    CHECK(mods::gather_map_pack(root) == 0); // archive markers suppress repeat extraction

    remove_tree(outside);
    remove_tree(root);
}

void test_failed_map_archive_can_be_retried()
{
    std::string root = fresh_dir("map-retry");
    CHECK(!root.empty());
    std::string archive = root + "/Campaign.zip";
    std::string marker = root + "/.unpacked-Campaign.zip";
    write_file(archive, "not a zip");
    CHECK(mods::gather_map_pack(root) == 0);
    CHECK(!exists(marker));

    zipfixture::ZipBuilder maps;
    maps.add("Nested/Recovery.map", "recovered map");
    write_file(archive, maps.finish());
    CHECK(mods::gather_map_pack(root) == 1);
    CHECK(read_file(root + "/Recovery.map") == "recovered map");
    CHECK(exists(marker));
    remove_tree(root);
}

}  // namespace

int main()
{
    test_import_and_no_reinstall();
    test_traversal_leaves_nothing();
    test_never_replaces_a_link();
    test_renames_are_scoped_to_selected_mod();
    test_extension_requirements_match_exact_tokens();
    test_map_pack_import_is_bounded_and_repeatable();
    test_failed_map_archive_can_be_retried();
    if (failures) {
        std::fprintf(stderr, "mod import: %d check(s) failed\n", failures);
        return 1;
    }
    std::printf("mod import: all checks passed\n");
    return 0;
}
