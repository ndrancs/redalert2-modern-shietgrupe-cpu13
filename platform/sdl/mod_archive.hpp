// SPDX-License-Identifier: GPL-3.0-or-later
// The mod archive import's safety budget (PLANTOMODS M3): what a .zip may
// contain before it is unpacked, and which paths are acceptable. Pure (no
// filesystem), host-tested by tests/mod_archive_test.cpp; mod_extract.cpp
// streams the entries and mod_import.cpp does the I/O. The limits are generous
// for real mods and small enough that a hostile archive cannot exhaust the
// phone's memory or storage.
#pragma once

#include <cstdint>
#include <set>
#include <string>

namespace mods {

struct ArchiveLimits {
    uint64_t max_entries = 20000;          // files and folders
    uint64_t max_path = 512;               // one entry's path, in bytes
    uint64_t max_entry = 512ull << 20;     // one file, uncompressed (512 MiB)
    uint64_t max_total = 4ull << 30;       // the whole archive, uncompressed (4 GiB)
    uint64_t max_ratio = 400;              // uncompressed bytes per compressed one
    uint64_t ratio_slack = 1ull << 20;     // a small entry may still expand a lot
    uint64_t free_reserve = 256ull << 20;  // left on the device after the import
    uint64_t max_zip = 2ull << 30;         // the .zip file itself, compressed (2 GiB)
};

// One archive entry's name as a safe relative path: '\' as '/', empty and "."
// components dropped, no "..", no absolute or drive path, no NUL or control
// character, no ':' (a Windows drive or stream), and within max_path bytes.
// False leaves `out` untouched.
inline bool normalize_entry_name(std::string const &raw, std::string &out, uint64_t max_path)
{
    if (raw.empty() || raw[0] == '/' || raw[0] == '\\') return false;
    if (raw.find('\0') != std::string::npos) return false;
    std::string result;
    size_t at = 0;
    while (at <= raw.size()) {
        size_t end = raw.find_first_of("/\\", at);
        if (end == std::string::npos) end = raw.size();
        std::string part = raw.substr(at, end - at);
        at = end + 1;
        if (part.empty() || part == ".") continue;
        if (part == "..") return false;
        for (char c : part)
            if (c == ':' || (unsigned char)c < 0x20) return false;
        if (!result.empty()) result += '/';
        result += part;
    }
    if (result.empty() || result.size() > max_path) return false;
    out = result;
    return true;
}

// The running totals of one archive, checked entry by entry. A duplicate or
// case-colliding path is refused too (on a case-insensitive filesystem the
// second entry would silently replace the first), and so is a file used as a
// folder or the other way round.
struct ArchiveBudget {
    ArchiveLimits limits;
    uint64_t entries = 0;
    uint64_t total = 0;
    std::set<std::string> paths;   // lower-cased paths, folders without their '/'
    std::set<std::string> dirs;
    std::set<std::string> files;

    // Whether one entry fits; false leaves `why` with the reason and changes
    // nothing.
    bool add(std::string const &raw_name, uint64_t compressed, uint64_t uncompressed, std::string &why,
             bool directory = false)
    {
        std::string name;
        if (!normalize_entry_name(raw_name, name, limits.max_path)) {
            why = "an entry has an unusable path";
            return false;
        }
        std::string key = name;
        for (char &c : key) c = c >= 'A' && c <= 'Z' ? (char)(c - 'A' + 'a') : c;
        if (paths.count(key)) {
            why = "two entries share the path " + name;
            return false;
        }
        if (directory ? files.count(key) : dirs.count(key)) {
            why = std::string(directory ? "a folder has the name of a file: " : "a file has the name of a folder: ")
                + name;
            return false;
        }
        // Every parent must be a folder, not a file.
        for (size_t slash = key.find('/'); slash != std::string::npos; slash = key.find('/', slash + 1)) {
            std::string parent = key.substr(0, slash);
            if (files.count(parent)) {
                why = "a file is also used as a folder: " + parent;
                return false;
            }
        }
        if (entries + 1 > limits.max_entries) {
            why = "too many entries";
            return false;
        }
        if (uncompressed > limits.max_entry) {
            why = "an entry is too large (" + std::to_string(uncompressed) + " bytes)";
            return false;
        }
        if (uncompressed > compressed * limits.max_ratio + limits.ratio_slack) {
            why = "an entry expands too much";
            return false;
        }
        if (total + uncompressed > limits.max_total || total + uncompressed < total) {
            why = "the archive is too large";
            return false;
        }
        // Commit only once the whole entry fits.
        paths.insert(key);
        (directory ? dirs : files).insert(key);
        for (size_t slash = key.find('/'); slash != std::string::npos; slash = key.find('/', slash + 1))
            dirs.insert(key.substr(0, slash));
        ++entries;
        total += uncompressed;
        return true;
    }

    // A path an entry may have: not empty, within the length limit, no NUL.
    bool path_fits(std::string const &name) const
    {
        std::string out;
        return normalize_entry_name(name, out, limits.max_path);
    }
};

}  // namespace mods
