// SPDX-License-Identifier: GPL-3.0-or-later
// The game-file importer's decisions, apart from the app and SDL so they can be
// unit-tested on a host (tests/import_support_test.cpp): which source folders may be
// imported, and the staging -> live swap that never destroys the only good copy.
#pragma once
#include <dirent.h>
#include <errno.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include <string>

namespace import_support {

inline bool is_dir(const std::string &path)
{
    struct stat st;
    return !path.empty() && stat(path.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}

// Removes a folder and everything under it (an ordinary file is unlinked).
inline void remove_tree(const std::string &path)
{
    if (DIR *d = opendir(path.c_str())) {
        while (struct dirent *e = readdir(d)) {
            if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
            std::string child = path + "/" + e->d_name;
            if (is_dir(child)) remove_tree(child);
            else unlink(child.c_str());
        }
        closedir(d);
    }
    rmdir(path.c_str());
}

// path is root or inside it (both real, absolute, without a trailing slash).
inline bool under(const std::string &path, const std::string &root)
{
    if (root.empty() || path.compare(0, root.size(), root) != 0) return false;
    return path.size() == root.size() || path[root.size()] == '/';
}

// Whether the picked folder may be imported. A folder outside the app's own
// storage always may (the installation, a USB drive). Inside it, only the SAF
// staging folder the picker copied the tree to: never the game's data or its swap
// folders, the saves, the logs or the mods - an import from there could destroy
// them - and never a folder that contains the app's storage.
inline bool source_allowed(const std::string &real_source, const std::string &real_support,
                           const std::string &real_saf_staging)
{
    if (real_source.empty() || real_support.empty()) return true;
    if (under(real_support, real_source)) return false;      // the source is an ancestor of our storage
    if (!under(real_source, real_support)) return true;      // outside the app's own files
    return !real_saf_staging.empty() && under(real_source, real_saf_staging);
}

// Puts staging in place of dir, keeping the old files under previous until the new
// ones are there; "" on success, else why (dir is then unchanged or restored).
inline std::string swap_in(const std::string &dir, const std::string &staging, const std::string &previous)
{
    if (!is_dir(staging)) return "the staged files are missing";
    // A leftover previous from an interrupted swap: it is the only copy when dir is
    // gone (put it back), else stale (dir was already swapped in).
    if (!is_dir(dir) && is_dir(previous)) rename(previous.c_str(), dir.c_str());
    else if (is_dir(dir) && is_dir(previous)) remove_tree(previous);
    bool had_old = is_dir(dir);
    if (had_old && rename(dir.c_str(), previous.c_str()) != 0) return "the old files could not be moved aside";
    if (rename(staging.c_str(), dir.c_str()) != 0) {
        if (had_old) rename(previous.c_str(), dir.c_str());
        return "the new files could not be put in place";
    }
    remove_tree(previous);
    return "";
}

// A start after an import that stopped between its renames: the old files under
// previous are put back when the live folder is missing, and a stale previous (the
// swap had completed) is removed.
inline void recover(const std::string &dir, const std::string &previous)
{
    if (!is_dir(previous)) return;
    if (!is_dir(dir)) rename(previous.c_str(), dir.c_str());
    else remove_tree(previous);
}

}  // namespace import_support
