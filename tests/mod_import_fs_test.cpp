// SPDX-License-Identifier: GPL-3.0-or-later
// Host regression test for the mod importer's real filesystem work
// (mod_import.cpp): staging, atomic publication, containment, links,
// cancellation and the archive-retirement rule. Runs on a POSIX host (CI's
// Ubuntu runner); the archive reader itself is tests/mod_extract_test.cpp.
#include "mod_import.hpp"

#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>

#include <atomic>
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
    CHECK(!exists(root + "/Mod.zip"));
    CHECK(exists(root + "/Mod.zip.imported"));
    CHECK(no_staging(root));
    // The player removes the mod: the kept archive must not bring it back.
    remove_tree(root + "/Mod");
    CHECK(mods::import_zips(root) == 0);
    CHECK(!exists(root + "/Mod"));
    remove_tree(root);
}

void test_csf_tables_are_ordered_and_profile_scoped()
{
    std::string root = fresh_dir("csf");
    CHECK(!root.empty());
    write_file(root + "/StringTable99.CSF", "last");
    write_file(root + "/stringtable02.csf", "middle");
    write_file(root + "/stringtable00.csf", "first");
    write_file(root + "/StringTable00.CSF", "ambiguous alias");
    write_file(root + "/stringtable100.csf", "ignored");
    write_file(root + "/stringtablexx.csf", "ignored");
    std::vector<std::pair<std::string, std::string>> tables;
    CHECK(mods::mod_csf_tables(root, tables));
    CHECK(tables.size() == 2);
    CHECK(tables[0].second == "middle");
    CHECK(tables[1].second == "last");
    CHECK(!mods::mod_csf_tables(root + "/missing", tables));
    CHECK(tables.empty());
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
    // A pre-made staging link is never followed either.
    CHECK(symlink(outside.c_str(), (root + "/.importing-Other").c_str()) == 0);
    zipfixture::ZipBuilder c;
    c.add("y.txt", "y");
    write_file(root + "/Other.zip", c.finish());
    CHECK(mods::import_zips(root) == 1);
    CHECK(is_dir(root + "/Other"));
    CHECK(!exists(outside + "/y.txt"));
    CHECK(read_file(outside + "/keep.txt") == "keep");
    remove_tree(outside);
    remove_tree(root);
}

void test_cancel()
{
    std::string root = fresh_dir("cancel");
    CHECK(!root.empty());
    zipfixture::ZipBuilder b;
    b.add("big.bin", std::string(400000, 'a'), zipfixture::deflated());
    write_file(root + "/big.zip", b.finish());
    std::atomic<bool> cancel{false};
    mods::ImportControl control;
    control.cancel = &cancel;
    control.user = &cancel;
    control.progress = [](void *user, uint64_t, uint64_t) { ((std::atomic<bool> *)user)->store(true); };
    CHECK(mods::import_zips(root, &control) == 0);
    CHECK(!exists(root + "/big"));
    CHECK(exists(root + "/big.zip"));   // kept for a retry
    CHECK(no_staging(root));
    // A retry without cancellation succeeds.
    CHECK(mods::import_zips(root) == 1);
    CHECK(is_dir(root + "/big"));
    remove_tree(root);
}

void test_archive_aliases_are_scoped_to_selected_mod()
{
    std::string root = fresh_dir("mod-alias");
    CHECK(!root.empty());
    write_file(root + "/mod.ini", "[Mod]\nName=Fixture\n[Renames]\nEXPANDMD95.MIX=custom95.mix\n");
    write_file(root + "/EXPANDMO94.MIX", "mo94");
    write_file(root + "/EXPANDXY96.MIX", "xy96");
    std::vector<std::pair<std::string, std::string>> aliases;
    CHECK(mods::mod_renames(root, aliases));
    CHECK(aliases.size() == 3);
    bool inferred94 = false, explicit95 = false, inferred96 = false;
    for (auto const &entry : aliases) {
        inferred94 |= entry.first == "EXPANDMD94.MIX" && entry.second == "EXPANDMO94.MIX";
        explicit95 |= entry.first == "EXPANDMD95.MIX" && entry.second == "custom95.mix";
        inferred96 |= entry.first == "EXPANDMD96.MIX" && entry.second == "EXPANDXY96.MIX";
    }
    CHECK(inferred94 && explicit95 && inferred96);

    std::string other = root + "-other";
    mkdir(other.c_str(), 0755);
    write_file(other + "/EXPANDZZ01.MIX", "zz01");
    CHECK(mods::mod_renames(other, aliases));
    CHECK(aliases.size() == 1 && aliases[0].first == "EXPANDMD01.MIX" && aliases[0].second == "EXPANDZZ01.MIX");
    remove_tree(other);
    remove_tree(root);
}

}  // namespace

int main()
{
    test_import_and_no_reinstall();
    test_csf_tables_are_ordered_and_profile_scoped();
    test_traversal_leaves_nothing();
    test_never_replaces_a_link();
    test_cancel();
    test_archive_aliases_are_scoped_to_selected_mod();
    if (failures) {
        std::fprintf(stderr, "mod import: %d check(s) failed\n", failures);
        return 1;
    }
    std::printf("mod import: all checks passed\n");
    return 0;
}
