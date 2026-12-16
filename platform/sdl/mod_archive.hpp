// SPDX-License-Identifier: GPL-3.0-or-later
// The mod archive import's safety budget (PLANTOMODS M3): what a .zip may
// contain before it is unpacked, and which paths are acceptable. Pure (no
// filesystem), host-tested by tests/mod_archive_test.cpp; mod_import.cpp does
// the I/O. The limits are generous for real mods and small enough that a
// hostile archive cannot exhaust the phone's memory or storage.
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

// The running totals of one archive, checked entry by entry. A duplicate or
// case-colliding path is refused too: on a case-insensitive filesystem the
// second entry would silently replace the first.
struct ArchiveBudget {
    ArchiveLimits limits;
    uint64_t entries = 0;
    uint64_t total = 0;
    std::set<std::string> seen;   // lower-cased paths

    // Whether one entry fits; false leaves `why` with the reason.
    bool add(std::string const &name, uint64_t compressed, uint64_t uncompressed, std::string &why)
    {
        if (!path_fits(name)) {
            why = "an entry has an unusable path";
            return false;
        }
        std::string key = name;
        for (char &c : key) c = c >= 'A' && c <= 'Z' ? (char)(c - 'A' + 'a') : c;
        if (!seen.insert(key).second) {
            why = "two entries share the path " + name;
            return false;
        }
        if (++entries > limits.max_entries) {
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
        total += uncompressed;
        return true;
    }

    // A path an entry may have: not empty, within the length limit, no NUL (a
    // C string would stop there and write another file).
    bool path_fits(std::string const &name) const
    {
        return !name.empty() && name.size() <= limits.max_path && name.find('\0') == std::string::npos;
    }
};

}  // namespace mods
