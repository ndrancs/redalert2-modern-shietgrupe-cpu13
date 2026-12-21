// SPDX-License-Identifier: GPL-3.0-or-later
// Mods in the app (lane C16, mod support level 3): a .zip put in a Mods folder (on iOS the app's
// Documents/Mods, which the Files app shows) is unpacked into a folder of its name at the app's
// start, and a mod's optional mod.ini names and describes it for the Enhancements page's Mod row.
// Native app code, not game code.
//
// The unpacking streams (mod_extract.hpp) into a private staging folder and is published with one
// rename; the staging folder's files are created relative to its own directory descriptor, never
// following a link. A successfully imported archive is renamed to <name>.zip.imported, so a mod
// the player removes later is not silently reinstalled from the kept archive.
//
// mod.ini (optional, in the mod's folder, any case):
//   [Mod]
//   Name=Shown on the Mod row (else the folder's name)
//   Description=Shown under the page when the row is chosen
#include "mod_import.hpp"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <unistd.h>

#include <string>
#include <utility>
#include <vector>

#include "mod_archive.hpp"
#include "mod_catalog.hpp"
#include "mod_extract.hpp"
#include "ra2port/mod_resources.hpp"

namespace {

bool is_dir(const std::string &p)
{
    struct stat st;
    return stat(p.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}

// The archive's bytes from an open file: bounded pread at any offset.
class FileSource : public mods::ArchiveSource {
public:
    explicit FileSource(int fd) : fd_(fd) {}
    uint64_t size() const override
    {
        struct stat st;
        return fstat(fd_, &st) == 0 && st.st_size > 0 ? (uint64_t)st.st_size : 0;
    }
    bool read_at(uint64_t offset, void *out, size_t len) override
    {
        char *at = (char *)out;
        while (len) {
            ssize_t n = pread(fd_, at, len, (off_t)offset);
            if (n <= 0) return false;
            at += n;
            offset += (uint64_t)n;
            len -= (size_t)n;
        }
        return true;
    }

private:
    int fd_;
};

// Writes the entries below one staging directory descriptor. Every path step is opened with
// O_NOFOLLOW and checked to be a real folder, so an entry (or a pre-existing staging link)
// can never escape; files are exclusive and never replace anything.
class PosixSink : public mods::ArchiveSink {
public:
    PosixSink(int root_fd, std::string root_path, mods::ImportControl *control)
        : root_fd_(root_fd), root_path_(std::move(root_path)), control_(control)
    {
    }
    bool make_dir(std::string const &path) override { return ensure_dir(path); }
    bool open_file(std::string const &path, uint64_t) override
    {
        size_t slash = path.find_last_of('/');
        std::string parent = slash == std::string::npos ? std::string() : path.substr(0, slash);
        std::string leaf = slash == std::string::npos ? path : path.substr(slash + 1);
        if (!parent.empty() && !ensure_dir(parent)) return false;
        int dir = open_dir(parent);
        if (dir < 0) return false;
        file_fd_ = openat(dir, leaf.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0644);
        close(dir);
        if (file_fd_ < 0) return false;
        file_path_ = path;
        return true;
    }
    bool write(void const *data, size_t len) override
    {
        char const *at = (char const *)data;
        while (len) {
            ssize_t n = ::write(file_fd_, at, len);
            if (n <= 0) return false;
            at += n;
            len -= (size_t)n;
        }
        return true;
    }
    bool close_file() override
    {
        bool ok = fsync(file_fd_) == 0;
        ok = close(file_fd_) == 0 && ok;
        file_fd_ = -1;
        file_path_.clear();
        return ok;
    }
    void abort_file() override
    {
        if (file_fd_ >= 0) {
            close(file_fd_);
            file_fd_ = -1;
        }
        if (file_path_.empty()) return;
        size_t slash = file_path_.find_last_of('/');
        int dir = open_dir(slash == std::string::npos ? std::string() : file_path_.substr(0, slash));
        if (dir >= 0) {
            unlinkat(dir, (slash == std::string::npos ? file_path_ : file_path_.substr(slash + 1)).c_str(), 0);
            close(dir);
        }
        file_path_.clear();
    }
    uint64_t free_bytes() const override
    {
        struct statvfs st;
        if (statvfs(root_path_.c_str(), &st) != 0) return 0;
        return (uint64_t)st.f_bavail * (uint64_t)st.f_frsize;
    }
    void progress(uint64_t done, uint64_t total) override
    {
        if (control_ && control_->progress) control_->progress(control_->user, done, total);
    }
    bool cancelled() const override { return control_ && control_->cancel && control_->cancel->load(); }

private:
    // An owned descriptor of a folder below the root ("" is the root itself): every step is a
    // real folder, never a link.
    int open_dir(std::string const &rel) const
    {
        int fd = dup(root_fd_);
        size_t at = 0;
        while (fd >= 0 && at < rel.size()) {
            size_t end = rel.find('/', at);
            if (end == std::string::npos) end = rel.size();
            std::string part = rel.substr(at, end - at);
            at = end + 1;
            if (part.empty() || part == ".") continue;
            int next = openat(fd, part.c_str(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
            close(fd);
            fd = next;
        }
        return fd;
    }
    bool ensure_dir(std::string const &rel)
    {
        int fd = dup(root_fd_);
        if (fd < 0) return false;
        size_t at = 0;
        while (at < rel.size()) {
            size_t end = rel.find('/', at);
            if (end == std::string::npos) end = rel.size();
            std::string part = rel.substr(at, end - at);
            at = end + 1;
            if (part.empty() || part == ".") continue;
            if (mkdirat(fd, part.c_str(), 0755) != 0 && errno != EEXIST) {
                close(fd);
                return false;
            }
            struct stat st;
            if (fstatat(fd, part.c_str(), &st, AT_SYMLINK_NOFOLLOW) != 0 || !S_ISDIR(st.st_mode)) {
                close(fd);
                return false;
            }
            int next = openat(fd, part.c_str(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
            close(fd);
            if (next < 0) return false;
            fd = next;
        }
        close(fd);
        return true;
    }

    int root_fd_;
    std::string root_path_;
    mods::ImportControl *control_;
    int file_fd_ = -1;
    std::string file_path_;
};

// Removes one staging folder we created: links are unlinked, never followed, and only real
// folders are descended into.
void remove_tree_at(int dirfd)
{
    DIR *d = fdopendir(dup(dirfd));
    if (!d) return;
    while (struct dirent *e = readdir(d)) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        struct stat st;
        if (fstatat(dirfd, e->d_name, &st, AT_SYMLINK_NOFOLLOW) != 0) continue;
        if (S_ISDIR(st.st_mode)) {
            int child = openat(dirfd, e->d_name, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
            if (child >= 0) {
                remove_tree_at(child);
                close(child);
            }
            unlinkat(dirfd, e->d_name, AT_REMOVEDIR);
        } else {
            unlinkat(dirfd, e->d_name, 0);
        }
    }
    closedir(d);
}

// A fresh staging folder below Mods (exclusive: mkdirat is the lock).
std::string make_staging(int root, const std::string &name)
{
    for (int n = 0; n < 100; ++n) {
        std::string candidate = ".importing-" + name + (n ? "-" + std::to_string(n) : "");
        if (mkdirat(root, candidate.c_str(), 0700) == 0) return candidate;
        if (errno != EEXIST) return std::string();
    }
    return std::string();
}

// The archive is done with (imported, or its folder already exists): rename it out of the
// pending .zip list but keep the file. A name already taken gets a number.
void retire_archive(int root, const std::string &zip)
{
    std::string base = zip + ".imported";
    for (int n = 0; n < 100; ++n) {
        std::string target = n ? base + "-" + std::to_string(n) : base;
        struct stat st;
        if (fstatat(root, target.c_str(), &st, AT_SYMLINK_NOFOLLOW) == 0) continue;
        if (renameat(root, zip.c_str(), root, target.c_str()) == 0) return;
        return;
    }
}

// The mod.ini of a mod folder (any case), or empty.
std::string mod_ini_path(std::string const &mod_dir)
{
    std::string path;
    if (DIR *d = opendir(mod_dir.c_str())) {
        while (struct dirent *e = readdir(d))
            if (!strcasecmp(e->d_name, "mod.ini")) path = mod_dir + "/" + e->d_name;
        closedir(d);
    }
    return path;
}

}  // namespace

namespace mods {

int import_zips(const std::string &mods_dir, ImportControl *control)
{
    int imported = 0;
    DIR *d = opendir(mods_dir.c_str());
    if (!d) return 0;
    std::vector<std::string> archives, unsupported;
    while (struct dirent *e = readdir(d)) {
        size_t len = strlen(e->d_name);
        if (e->d_name[0] == '.' || len <= 4) continue;
        char const *ext = e->d_name + len - 4;
        if (!strcasecmp(ext, ".zip")) archives.push_back(e->d_name);
        else if (!strcasecmp(ext, ".rar") || !strcasecmp(ext, ".7z"))
            unsupported.push_back(e->d_name);
    }
    closedir(d);
    for (std::string const &name : unsupported)
        fprintf(stderr, "mods: %s is not imported: a .zip archive or an unpacked folder is needed\n",
                name.c_str());
    int root = open(mods_dir.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (root < 0) return 0;
    for (const std::string &zip : archives) {
        if (control && control->cancel && control->cancel->load()) break;
        std::string name = zip.substr(0, zip.size() - 4);
        struct stat st;
        // A folder of that name: the archive was imported already (by an older build, or by
        // hand): retire it so removing the mod later does not reinstall it. Anything else
        // with that name (a link, a file) is not ours to replace.
        if (fstatat(root, name.c_str(), &st, AT_SYMLINK_NOFOLLOW) == 0 && S_ISDIR(st.st_mode)) {
            retire_archive(root, zip);
            continue;
        }
        std::string staging = make_staging(root, name);
        if (staging.empty()) continue;
        int stage = openat(root, staging.c_str(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
        int zip_fd = stage < 0 ? -1 : openat(root, zip.c_str(), O_RDONLY | O_NOFOLLOW | O_CLOEXEC);
        bool ok = false;
        std::string why = "the archive cannot be opened";
        if (zip_fd >= 0) {
            FileSource source(zip_fd);
            PosixSink sink(stage, mods_dir + "/" + staging, control);
            ExtractResult result = extract_zip(source, sink);
            ok = result.ok;
            why = result.why;
        }
        if (zip_fd >= 0) close(zip_fd);
        if (ok && fstatat(root, name.c_str(), &st, AT_SYMLINK_NOFOLLOW) != 0
            && renameat(root, staging.c_str(), root, name.c_str()) == 0) {
            retire_archive(root, zip);
            fprintf(stderr, "mods: %s unpacked into Mods/%s\n", zip.c_str(), name.c_str());
            ++imported;
            continue;
        }
        if (ok) why = "the mod folder appeared while importing";
        if (stage >= 0) {
            // Only our own fresh staging folder is deleted, by descriptor.
            remove_tree_at(stage);
            close(stage);
        }
        unlinkat(root, staging.c_str(), AT_REMOVEDIR);
        fprintf(stderr, "mods: %s not imported: %s\n", zip.c_str(), why.c_str());
    }
    close(root);
    return imported;
}

bool manifest(const std::string &mod_dir, std::string *name, std::string *description)
{
    Info info;
    if (!mod_info(mod_dir, info)) return false;
    if (!info.name.empty() && name) *name = info.name;
    if (!info.description.empty() && description) *description = info.description;
    return !info.name.empty() || !info.description.empty();
}

bool mod_info(const std::string &mod_dir, Info &info)
{
    std::string path = mod_ini_path(mod_dir);
    bool has_ares = false, has_phobos = false;
    if (DIR *d = opendir(mod_dir.c_str())) {
        while (struct dirent *e = readdir(d)) {
            if (!strcasecmp(e->d_name, "ares.dll")) has_ares = true;
            else if (!strcasecmp(e->d_name, "phobos.dll")) has_phobos = true;
        }
        closedir(d);
    }
    FILE *f = path.empty() ? nullptr : fopen(path.c_str(), "r");
    Info parsed;
    if (f) {
        std::string text;
        char chunk[4096];
        size_t n;
        while ((n = fread(chunk, 1, sizeof chunk, f)) > 0) text.append(chunk, n);
        fclose(f);
        parse_manifest(text, parsed);
    }
    // The caller's values stay when the manifest does not give them.
    if (!parsed.name.empty()) info.name = parsed.name;
    if (!parsed.description.empty()) info.description = parsed.description;
    if (!parsed.version.empty()) info.version = parsed.version;
    if (!parsed.game.empty()) info.game = parsed.game;
    if (!parsed.requires_ext.empty()) info.requires_ext = parsed.requires_ext;
    // The layers the folder's own DLLs name count whether or not the manifest is
    // valid (it may be absent): only the names are checked, never loaded.
    info.requires_ext = mods::with_shipped_layers(info.requires_ext, has_ares, has_phobos);
    return f != nullptr || has_ares || has_phobos;
}

bool mod_ini_text(const std::string &mod_dir, std::string &text)
{
    std::string path = mod_ini_path(mod_dir);
    FILE *f = path.empty() ? nullptr : fopen(path.c_str(), "rb");
    if (!f) return false;
    text.clear();
    char chunk[4096];
    size_t n;
    while ((n = fread(chunk, 1, sizeof chunk, f)) > 0) text.append(chunk, n);
    fclose(f);
    return true;
}

bool mod_renames(const std::string &mod_dir, std::vector<std::pair<std::string, std::string>> &out)
{
    out.clear();
    std::string text;
    ra2port::modres::RenameTable table;
    std::string why;
    if (mod_ini_text(mod_dir, text)) ra2port::modres::add_renames_ini(text, table, &why);
    if (!why.empty()) fprintf(stderr, "mods: %s: %s\n", mod_dir.c_str(), why.c_str());
    std::vector<std::string> files;
    if (DIR *d = opendir(mod_dir.c_str())) {
        while (struct dirent *e = readdir(d)) {
            if (e->d_name[0] == '.') continue;
            struct stat st;
            std::string path = mod_dir + "/" + e->d_name;
            if (stat(path.c_str(), &st) == 0 && S_ISREG(st.st_mode)) files.push_back(e->d_name);
        }
        closedir(d);
    }
    for (ra2port::modres::Rename const &rename : ra2port::modres::discover_numbered_mix_renames(files)) {
        if (!table.add(rename.from, rename.to, &why))
            fprintf(stderr, "mods: %s: inferred archive alias %s=%s skipped: %s\n",
                    mod_dir.c_str(), rename.from.c_str(), rename.to.c_str(), why.c_str());
    }
    for (ra2port::modres::Rename const &rename : table.entries()) out.push_back({rename.from, rename.to});
    return !out.empty();
}

bool mod_csf_tables(const std::string &mod_dir, std::vector<std::pair<std::string, std::string>> &out)
{
    out.clear();
    std::string paths[100];
    bool ambiguous[100] = {};
    DIR *d = opendir(mod_dir.c_str());
    if (!d) return false;
    while (struct dirent *e = readdir(d)) {
        std::string name = e->d_name;
        if (name.size() != 17 || strncasecmp(name.c_str(), "stringtable", 11) ||
            name[11] < '0' || name[11] > '9' || name[12] < '0' || name[12] > '9' ||
            strcasecmp(name.c_str() + 13, ".csf")) continue;
        unsigned index = (unsigned)(name[11] - '0') * 10 + (unsigned)(name[12] - '0');
        if (!paths[index].empty() && paths[index] != mod_dir + "/" + name)
            ambiguous[index] = true;
        else
            paths[index] = mod_dir + "/" + name;
    }
    closedir(d);
    for (unsigned i = 0; i < 100; ++i) {
        if (ambiguous[i]) {
            fprintf(stderr, "mod: ambiguous stringtable%02u.csf files; skipping layer\n", i);
            continue;
        }
        if (paths[i].empty()) continue;
        struct stat st;
        if (lstat(paths[i].c_str(), &st) != 0 || !S_ISREG(st.st_mode)) {
            fprintf(stderr, "mod: CSF table is not a regular file: %s\n", paths[i].c_str());
            continue;
        }
        FILE *f = fopen(paths[i].c_str(), "rb");
        if (!f) { fprintf(stderr, "mod: cannot read %s\n", paths[i].c_str()); continue; }
        if (fseek(f, 0, SEEK_END) != 0) { fclose(f); continue; }
        long length = ftell(f);
        if (length < 0 || (unsigned long)length > ra2port::modres::kMaxCsfBytes || fseek(f, 0, SEEK_SET) != 0) {
            fprintf(stderr, "mod: refusing oversized CSF %s\n", paths[i].c_str()); fclose(f); continue;
        }
        std::string bytes((size_t)length, '\0');
        bool read_ok = bytes.empty() || fread(&bytes[0], 1, bytes.size(), f) == bytes.size();
        fclose(f);
        if (!read_ok) { fprintf(stderr, "mod: short read from %s\n", paths[i].c_str()); continue; }
        out.push_back({paths[i], std::move(bytes)});
    }
    return !out.empty();
}

std::string mod_root_of(const std::string &folder)
{    std::string root = folder;
    for (int level = 0; level < 3; ++level) {
        std::vector<std::string> children;
        if (DIR *d = opendir(root.c_str())) {
            while (struct dirent *e = readdir(d)) {
                if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
                children.push_back(is_dir(root + "/" + e->d_name) ? e->d_name + std::string("/") : e->d_name);
            }
            closedir(d);
        }
        std::string next = mod_root(root, children);
        if (next == root) break;
        root = next;
    }
    return root;
}

}  // namespace mods
