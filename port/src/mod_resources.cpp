// SPDX-License-Identifier: GPL-3.0-or-later
// The pure core of a mod's resource remapping (ra2port/mod_resources.hpp):
// mod.ini [Renames], [Sources] and [Strings], and a bounded CSF reader. Host
// code only (no Win32, no game types), so tests/mod_resources_test.cpp builds
// it on a POSIX host as it is.
#include "ra2port/mod_resources.hpp"

#include <cctype>
#include <cstring>
#include <utility>

namespace ra2port {
namespace modres {

namespace {

std::string folded(std::string s)
{
    for (char &c : s) c = (char)tolower((unsigned char)c);
    return s;
}

std::string trimmed(const std::string &s)
{
    size_t a = 0, b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r' || s[a] == '\n')) ++a;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r' || s[b - 1] == '\n')) --b;
    return s.substr(a, b - a);
}

void add_reason(std::string *why, const std::string &reason)
{
    if (!why) return;
    if (!why->empty()) *why += "; ";
    *why += reason;
}

// A mod.ini's lines, in file order: fn(section, key, value). BOM skipped, full
// line ';'/'#' comments dropped, names left as written (callers fold them).
template <class Fn>
void for_each_ini(const std::string &text, Fn fn)
{
    size_t at = 0;
    if (text.size() >= 3 && (unsigned char)text[0] == 0xEF && (unsigned char)text[1] == 0xBB
        && (unsigned char)text[2] == 0xBF)
        at = 3;
    std::string section;
    while (at <= text.size()) {
        size_t end = text.find('\n', at);
        if (end == std::string::npos) end = text.size();
        std::string line = trimmed(text.substr(at, end - at));
        at = end + 1;
        if (line.empty() || line[0] == ';' || line[0] == '#') continue;
        if (line[0] == '[') {
            size_t close = line.find(']');
            if (close != std::string::npos) section = trimmed(line.substr(1, close - 1));
            continue;
        }
        size_t equals = line.find('=');
        if (equals == std::string::npos) continue;
        fn(section, trimmed(line.substr(0, equals)), trimmed(line.substr(equals + 1)));
    }
}

std::vector<std::string> split_list(const std::string &s, char sep)
{
    std::vector<std::string> out;
    size_t at = 0;
    while (at <= s.size()) {
        size_t end = s.find(sep, at);
        if (end == std::string::npos) end = s.size();
        std::string part = trimmed(s.substr(at, end - at));
        if (!part.empty()) out.push_back(part);
        at = end + 1;
    }
    return out;
}

uint32_t le32(const unsigned char *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

// UTF-16 code units (already XOR-decoded) to UTF-8, stopping at the first NUL as
// the game's decoder does. Lone surrogates become U+FFFD.
bool utf16_to_utf8(const uint16_t *units, size_t count, std::string &out)
{
    out.clear();
    for (size_t i = 0; i < count; ++i) {
        uint32_t c = units[i];
        if (c == 0) break;
        if (c >= 0xD800 && c <= 0xDBFF && i + 1 < count && units[i + 1] >= 0xDC00 && units[i + 1] <= 0xDFFF) {
            c = 0x10000 + ((c - 0xD800) << 10) + (units[i + 1] - 0xDC00);
            ++i;
        } else if (c >= 0xD800 && c <= 0xDFFF) {
            c = 0xFFFD;
        }
        if (c < 0x80) {
            out.push_back((char)c);
        } else if (c < 0x800) {
            out.push_back((char)(0xC0 | (c >> 6)));
            out.push_back((char)(0x80 | (c & 0x3F)));
        } else if (c < 0x10000) {
            out.push_back((char)(0xE0 | (c >> 12)));
            out.push_back((char)(0x80 | ((c >> 6) & 0x3F)));
            out.push_back((char)(0x80 | (c & 0x3F)));
        } else {
            out.push_back((char)(0xF0 | (c >> 18)));
            out.push_back((char)(0x80 | ((c >> 12) & 0x3F)));
            out.push_back((char)(0x80 | ((c >> 6) & 0x3F)));
            out.push_back((char)(0x80 | (c & 0x3F)));
        }
        if (out.size() > kMaxStringText) return false;
    }
    return true;
}

}  // namespace

bool plain_name(const std::string &name)
{
    if (name.empty() || name.size() > kMaxNameLength) return false;
    if (name == "." || name == "..") return false;
    for (unsigned char c : name) {
        if (c < 0x20 || c == 0x7F) return false;   // control characters (logs, file systems)
        if (c == '/' || c == '\\' || c == ':') return false;   // no path, no drive
    }
    return true;
}

// A rename pattern's '#' stands for one digit of the name, copied into the
// replacement's '#' in order (Lastowl's [Renames]: Mental Omega maps its
// EXPANDMD##.MIX to EXPANDMO##.MIX). Other characters match in any case.
bool pattern_digits(std::string const &pattern, std::string const &name, std::string *digits)
{
    if (pattern.size() != name.size()) return false;
    std::string captured;
    for (size_t i = 0; i < pattern.size(); ++i) {
        unsigned char p = (unsigned char)pattern[i], n = (unsigned char)name[i];
        if (p == '#') {
            if (n < '0' || n > '9') return false;
            captured += (char)n;
        } else if (std::tolower(p) != std::tolower(n)) {
            return false;
        }
    }
    if (digits) *digits = captured;
    return true;
}

std::string with_digits(std::string target, std::string const &digits)
{
    size_t used = 0;
    for (char &c : target) {
        if (c != '#') continue;
        if (used >= digits.size()) break;   // no digit left: the '#' stays
        c = digits[used++];
    }
    return target;
}

// ---------------------------------------------------------------------------
// [Renames]
// ---------------------------------------------------------------------------

bool RenameTable::add(const std::string &from, const std::string &to, std::string *why)
{
    if (!plain_name(from)) {
        add_reason(why, "rename '" + from + "': not a plain file name");
        return false;
    }
    if (!plain_name(to)) {
        add_reason(why, "rename '" + from + "' to '" + to + "': not a plain file name");
        return false;
    }
    for (const Rename &e : entries_)
        if (folded(e.from) == folded(from)) return true;   // first wins (mod root before game root)
    if (entries_.size() >= kMaxRenameEntries) {
        add_reason(why, "rename '" + from + "': the table is full");
        return false;
    }
    entries_.push_back({from, to});
    return true;
}

std::string RenameTable::apply(const std::string &name) const
{
    if (!plain_name(name)) return name;   // a path is never renamed
    std::string current = name;
    std::vector<std::string> seen{name};
    for (size_t hop = 0; hop <= kMaxRenameHops; ++hop) {
        std::string next;
        bool found = false;
        for (const Rename &e : entries_) {
            std::string digits;
            if (!pattern_digits(e.from, current, &digits)) continue;
            next = with_digits(e.to, digits);
            found = true;
            break;
        }
        if (!found) return current;
        for (const std::string &s : seen)
            if (folded(s) == folded(next)) return name;   // a cycle: no rename at all
        if (hop == kMaxRenameHops) return name;           // a chain too long: no rename at all
        seen.push_back(next);
        current = next;
    }
    return name;
}

bool add_renames_ini(const std::string &ini_text, RenameTable &table, std::string *why)
{
    bool ok = true;
    for_each_ini(ini_text, [&](const std::string &section, const std::string &key, const std::string &value) {
        if (folded(section) != "renames") return;
        size_t before = table.size();
        if (!table.add(key, value, why) && table.size() == before && table.size() >= kMaxRenameEntries) ok = false;
    });
    return ok;
}

std::vector<Rename> discover_numbered_mix_renames(const std::vector<std::string> &files)
{
    auto upper = [](std::string value) {
        for (char &c : value) c = (char)std::toupper((unsigned char)c);
        return value;
    };
    std::vector<std::string> names;
    names.reserve(files.size());
    for (std::string const &file : files) {
        if (file.find_first_of("/\\") == std::string::npos) names.push_back(upper(file));
    }
    std::vector<Rename> result;
    for (std::string const &name : names) {
        if (name.size() < 10 || name.substr(name.size() - 4) != ".MIX") continue;
        size_t marker = name.size() - 8;
        if (!std::isdigit((unsigned char)name[marker + 2]) ||
            !std::isdigit((unsigned char)name[marker + 3])) continue;
        std::string prefix = name.substr(0, marker);
        std::string suffix = name.substr(marker + 2);
        std::string candidate;
        size_t matches = 0;
        for (std::string const &other : names) {
            if (other.size() != name.size() || other.compare(0, prefix.size(), prefix) != 0 ||
                other.compare(marker + 2, suffix.size(), suffix) != 0 ||
                other.compare(marker, 2, "MD") == 0) continue;
            candidate = other;
            ++matches;
        }
        if (matches == 1) {
            std::string expected = prefix + "MD" + suffix;
            bool has_expected = false;
            for (std::string const &other : names) if (other == expected) has_expected = true;
            if (!has_expected) result.push_back({expected, candidate});
        }
    }
    return result;
}

// ---------------------------------------------------------------------------
// [Sources]
// ---------------------------------------------------------------------------

bool SourceTable::add(const std::string &file, const std::string &archive, std::string *why)
{
    if (!plain_name(file)) {
        add_reason(why, "source '" + file + "': not a plain file name");
        return false;
    }
    if (!plain_name(archive)) {
        add_reason(why, "source '" + file + "' from '" + archive + "': not a plain file name");
        return false;
    }
    size_t count = 0;
    for (const Source &e : entries_) {
        if (folded(e.file) != folded(file)) continue;
        ++count;
        if (folded(e.archive) == folded(archive)) return true;   // deduplicated
    }
    if (count >= kMaxSourceList) {
        add_reason(why, "source '" + file + "': too many archives");
        return false;
    }
    if (entries_.size() >= kMaxSourceEntries) {
        add_reason(why, "source '" + file + "': the table is full");
        return false;
    }
    entries_.push_back({file, archive});
    return true;
}

std::vector<std::string> SourceTable::archives(const std::string &file) const
{
    std::vector<std::string> out;
    std::string key = folded(file);
    for (const Source &e : entries_) {
        if (folded(e.file) != key) continue;
        bool listed = false;
        for (const std::string &a : out) listed = listed || folded(a) == folded(e.archive);
        if (!listed) out.push_back(e.archive);
    }
    return out;
}

std::vector<std::string> SourceTable::order(const std::string &file,
                                           const std::function<bool(const std::string &)> &available,
                                           std::vector<std::string> *skipped) const
{
    std::vector<std::string> out;
    for (const std::string &a : archives(file)) {
        if (available && !available(a)) {
            if (skipped) skipped->push_back(a + " (missing)");
            continue;
        }
        out.push_back(a);
    }
    return out;
}

bool add_sources_ini(const std::string &ini_text, SourceTable &table, std::string *why)
{
    bool ok = true;
    for_each_ini(ini_text, [&](const std::string &section, const std::string &key, const std::string &value) {
        if (folded(section) != "sources") return;
        for (const std::string &a : split_list(value, ',')) {
            size_t before = table.size();
            if (!table.add(key, a, why) && table.size() == before && table.size() >= kMaxSourceEntries) ok = false;
        }
    });
    return ok;
}

// ---------------------------------------------------------------------------
// [Strings] and CSF
// ---------------------------------------------------------------------------

bool StringTable::set(const std::string &label, const std::string &text, std::string *why)
{
    if (label.empty() || label.size() > kMaxStringLabel || label.find('\0') != std::string::npos) {
        add_reason(why, "string label '" + label.substr(0, 64) + "': unusable");
        return false;
    }
    if (text.size() > kMaxStringText || text.find('\0') != std::string::npos) {
        add_reason(why, "string '" + label.substr(0, 64) + "': the text is too large or has a NUL");
        return false;
    }
    std::u16string decoded;
    std::string encoding_why;
    if (!utf8_to_utf16(text, decoded, &encoding_why)) {
        add_reason(why, "string '" + label.substr(0, 64) + "': " + encoding_why);
        return false;
    }
    auto it = index_.find(folded(label));
    if (it != index_.end()) {
        StringEntry &e = entries_[it->second];
        if (bytes_ - e.text.size() + text.size() > kMaxStringBytes) {
            add_reason(why, "string '" + label.substr(0, 64) + "': the table is full");
            return false;
        }
        bytes_ = bytes_ - e.text.size() + text.size();
        e.text = text;
        return true;
    }
    if (entries_.size() >= kMaxStringEntries || bytes_ + text.size() > kMaxStringBytes) {
        add_reason(why, "string '" + label.substr(0, 64) + "': the table is full");
        return false;
    }
    index_[folded(label)] = entries_.size();
    entries_.push_back({label, text});
    bytes_ += text.size();
    return true;
}

const std::string *StringTable::find(const std::string &label) const
{
    auto it = index_.find(folded(label));
    return it == index_.end() ? nullptr : &entries_[it->second].text;
}

bool StringTable::apply(const StringTable &over, std::string *why)
{
    StringTable merged = *this;
    for (const StringEntry &e : over.entries_)
        if (!merged.set(e.label, e.text, why)) return false;
    *this = std::move(merged);
    return true;
}

void StringTable::clear()
{
    entries_.clear();
    index_.clear();
    bytes_ = 0;
}

bool utf8_to_utf16(const std::string &input, std::u16string &output, std::string *why)
{
    std::u16string decoded;
    for (size_t at = 0; at < input.size();) {
        unsigned char lead = (unsigned char)input[at++];
        uint32_t cp = 0;
        size_t extra = 0;
        if (lead <= 0x7F) cp = lead;
        else if (lead >= 0xC2 && lead <= 0xDF) { cp = lead & 0x1F; extra = 1; }
        else if (lead >= 0xE0 && lead <= 0xEF) { cp = lead & 0x0F; extra = 2; }
        else if (lead >= 0xF0 && lead <= 0xF4) { cp = lead & 0x07; extra = 3; }
        else { add_reason(why, "text is not valid UTF-8"); return false; }
        if (extra > input.size() - at) { add_reason(why, "text ends inside a UTF-8 sequence"); return false; }
        for (size_t i = 0; i < extra; ++i) {
            unsigned char next = (unsigned char)input[at++];
            if ((next & 0xC0) != 0x80) { add_reason(why, "text is not valid UTF-8"); return false; }
            cp = (cp << 6) | (next & 0x3F);
        }
        if ((extra == 1 && cp < 0x80) || (extra == 2 && cp < 0x800) ||
            (extra == 3 && cp < 0x10000) || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) {
            add_reason(why, "text contains an invalid UTF-8 code point");
            return false;
        }
        if (cp <= 0xFFFF) decoded.push_back((char16_t)cp);
        else {
            cp -= 0x10000;
            decoded.push_back((char16_t)(0xD800 + (cp >> 10)));
            decoded.push_back((char16_t)(0xDC00 + (cp & 0x3FF)));
        }
    }
    output.swap(decoded);
    return true;
}

bool add_strings_ini(const std::string &ini_text, StringTable &table, std::string *why)
{
    bool ok = true;
    for_each_ini(ini_text, [&](const std::string &section, const std::string &key, const std::string &value) {
        if (folded(section) != "strings") return;
        if (!table.set(key, value, why)) ok = false;
    });
    return ok;
}

bool parse_csf(const void *data, size_t size, StringTable &out, std::string *why)
{
    const unsigned char *p = (const unsigned char *)data;
    auto fail = [&](const char *reason) {
        add_reason(why, std::string("csf: ") + reason);
        return false;
    };
    if (!p || size < 24) return fail("truncated header");
    if (size > kMaxCsfBytes) return fail("file too large");
    if (le32(p) != 0x43534620u) return fail("not a CSF file");
    uint32_t labels = le32(p + 8), values = le32(p + 12);
    if (labels > kMaxCsfLabels || values > kMaxCsfValues) return fail("too many labels or values");
    StringTable parsed;
    size_t at = 24;
    uint32_t seen_labels = 0, seen_values = 0;
    while (at < size) {
        if (size - at < 4) return fail("trailing bytes");
        if (le32(p + at) != 0x4C424C20u) return fail("label signature");
        at += 4;
        if (size - at < 8) return fail("truncated label");
        uint32_t count = le32(p + at), name_len = le32(p + at + 4);
        at += 8;
        if (name_len > kMaxStringLabel || name_len > size - at) return fail("unusable label name");
        std::string label((const char *)p + at, name_len);
        at += name_len;
        if (++seen_labels > labels) return fail("more labels than the header says");
        bool first = true;
        for (uint32_t i = 0; i < count; ++i) {
            if (size - at < 4) return fail("truncated value");
            uint32_t signature = le32(p + at);
            at += 4;
            if (signature != 0x53545220u && signature != 0x53545257u) return fail("value signature");
            if (size - at < 4) return fail("truncated value");
            uint32_t length = le32(p + at);   // UTF-16 code units
            at += 4;
            // One unit is at most 3 UTF-8 bytes (a surrogate pair: 2 units, 4
            // bytes), so this also bounds the text before allocating it.
            if (length > kMaxStringText) return fail("text too long");
            if ((uint64_t)length * 2 > size - at) return fail("truncated text");
            std::vector<uint16_t> units(length);
            for (uint32_t u = 0; u < length; ++u)
                units[u] = (uint16_t)(p[at + 2 * u] | (p[at + 2 * u + 1] << 8)) ^ 0xFFFF;   // the game stores ~unit
            at += (size_t)length * 2;
            if (signature == 0x53545257u) {   // an extra ASCII value follows a wide one
                if (size - at < 4) return fail("truncated extra value");
                uint32_t extra = le32(p + at);
                at += 4;
                if (extra > size - at) return fail("truncated extra value");
                at += extra;
            }
            ++seen_values;
            if (!first) continue;   // the game's LoadString reads a label's first value
            first = false;
            std::string text;
            if (!utf16_to_utf8(units.data(), units.size(), text)) return fail("text too long");
            if (!parsed.set(label, text, why)) return false;
        }
    }
    if (seen_values > values) return fail("more values than the header says");
    return out.apply(parsed, why);
}

}  // namespace modres
}  // namespace ra2port
