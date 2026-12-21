// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-License-Identifier: GPL-3.0-or-later
// The pure core of a mod's resource remapping (PLANTOMODS M3): the mod.ini
// [Renames] file-name table the engine's requests go through, [Sources] (which
// archive to read a file from first) and [Strings]/CSF text overrides. No
// filesystem, no engine types: host-tested by tests/mod_resources_test.cpp;
// port/src/port_core.cpp and the engine fixups call it.
//
// Precedence: the tables are filled in layer order, mod root first and then the
// game root; the first entry for a name wins (RenameTable::add, SourceTable::add
// ignore later duplicates).
#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace ra2port {
namespace modres {

// Bounds: a mod archive is untrusted input, and every table below is kept
// small enough for the game's whole lifetime.
constexpr size_t kMaxRenameEntries = 256;
constexpr size_t kMaxRenameHops = 8;          // a chain a->b->c... is followed this far
constexpr size_t kMaxSourceEntries = 4096;
constexpr size_t kMaxSourceList = 64;         // archives remembered for one file name
constexpr size_t kMaxNameLength = 260;
constexpr size_t kMaxStringEntries = 65536;
constexpr size_t kMaxStringLabel = 256;
constexpr size_t kMaxStringText = 1u << 20;   // one text, UTF-8 bytes
constexpr size_t kMaxStringBytes = 16u << 20; // all texts
constexpr size_t kMaxCsfLabels = kMaxStringEntries;
constexpr size_t kMaxCsfValues = 262144;
constexpr size_t kMaxCsfBytes = 64u << 20;

// A plain file name: no separator, drive or NUL, not "."/"..", bounded, and no
// control character (it may end up in a log). The engine's directory part is
// never part of a table key.
bool plain_name(const std::string &name);

// ---------------------------------------------------------------------------
// [Renames]  from=to
// ---------------------------------------------------------------------------

struct Rename {
    std::string from, to;
};

class RenameTable {
public:
    // Adds from->to. False (with a reason) for a hostile or empty name, or a
    // full table. A from-name already present keeps its first mapping: the
    // mod root's mod.ini is read before the game root's. '#' in either name
    // stands for one digit of the file name (EXPANDMD##.MIX=EXPANDMO##.MIX).
    bool add(const std::string &from, const std::string &to, std::string *why = nullptr);
    // The name the engine should ask for, matching in any case ('#' matches a
    // digit, copied into the target's '#') and following chains up to
    // kMaxRenameHops. A name with a separator, an empty name, or a chain that
    // repeats (a cycle) or is too long is returned unchanged.
    std::string apply(const std::string &name) const;
    bool empty() const { return entries_.empty(); }
    size_t size() const { return entries_.size(); }
    const std::vector<Rename> &entries() const { return entries_; }

private:
    std::vector<Rename> entries_;
};

// Reads a mod.ini's [Renames] section (any case, BOM and line comments
// accepted, other sections ignored). Entries that cannot be used are named in
// `why`; the usable ones are still added. False only when the table is full.
bool add_renames_ini(const std::string &ini_text, RenameTable &table, std::string *why = nullptr);

// Infer standard `...MDnn.MIX` bootstrap names from a uniquely matching
// `...XXnn.MIX` archive present in the selected mod directory. Ambiguous
// alternatives are left unmapped and explicit mod.ini renames remain authoritative.
std::vector<Rename> discover_numbered_mix_renames(const std::vector<std::string> &files);

// ---------------------------------------------------------------------------
// [Sources]  file=archive[,archive...]
// ---------------------------------------------------------------------------

struct Source {
    std::string file, archive;
};

class SourceTable {
public:
    // Adds one file->archive preference. Duplicates (any case) are ignored;
    // the first line keeps the order. False for a hostile name or a full list.
    bool add(const std::string &file, const std::string &archive, std::string *why = nullptr);
    // The archives named for `file`, in preference order, deduplicated.
    std::vector<std::string> archives(const std::string &file) const;
    // The same list, keeping only archives `available` accepts. Rejected ones
    // go to `skipped` as "<archive> (missing)" so the caller can log them.
    std::vector<std::string> order(const std::string &file,
                                   const std::function<bool(const std::string &)> &available,
                                   std::vector<std::string> *skipped = nullptr) const;
    bool empty() const { return entries_.empty(); }
    size_t size() const { return entries_.size(); }

private:
    std::vector<Source> entries_;
};

bool add_sources_ini(const std::string &ini_text, SourceTable &table, std::string *why = nullptr);

// ---------------------------------------------------------------------------
// [Strings] and CSF text
// ---------------------------------------------------------------------------

struct StringEntry {
    std::string label, text;
};

// Labels are matched in any case; a set on an existing label replaces its text
// in place (the order of the first appearance is kept).
class StringTable {
public:
    bool set(const std::string &label, const std::string &text, std::string *why = nullptr);
    const std::string *find(const std::string &label) const;
    // Every entry of `over` replaces or adds here (a mod's CSF over the base's).
    // All or nothing: a merge that would pass a bound changes nothing.
    bool apply(const StringTable &over, std::string *why = nullptr);
    size_t size() const { return entries_.size(); }
    size_t text_bytes() const { return bytes_; }
    const std::vector<StringEntry> &entries() const { return entries_; }
    void clear();

private:
    std::vector<StringEntry> entries_;
    std::map<std::string, size_t> index_;   // folded label -> position
    size_t bytes_ = 0;
};

// Reads a mod.ini's [Strings] section: label=text (empty text kept).
bool add_strings_ini(const std::string &ini_text, StringTable &table, std::string *why = nullptr);

// Reads a .csf file's labels and wide values into `out` (first value of a
// label, UTF-8, XOR-decoded). Bounded: a truncated, over-long or malformed
// file is refused with a reason, and `out` keeps only what was fully read.
bool parse_csf(const void *data, size_t size, StringTable &out, std::string *why = nullptr);
inline bool parse_csf(const std::string &data, StringTable &out, std::string *why = nullptr)
{
    return parse_csf(data.data(), data.size(), out, why);
}

// Strict UTF-8 to UTF-16 conversion for mod string values. Invalid encodings
// are rejected instead of being silently truncated or treated as Latin-1.
bool utf8_to_utf16(const std::string &input, std::u16string &output, std::string *why = nullptr);

}  // namespace modres
}  // namespace ra2port
