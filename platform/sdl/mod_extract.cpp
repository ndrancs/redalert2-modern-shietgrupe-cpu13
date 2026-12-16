// SPDX-License-Identifier: GPL-3.0-or-later
// The streaming .zip reader behind mod_extract.hpp. Two passes over the
// archive's central directory: the first validates every entry against the
// budget and finds a single top folder, the second decompresses each entry in
// fixed 64 KiB chunks straight into the sink (no entry is ever held whole).
#include "mod_extract.hpp"

#include <algorithm>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

#ifdef RA2_MODS_ZLIB
#include <zlib.h>   // raw inflate only: the CRC-32 below is always ours
#endif

namespace mods {
namespace {

// CRC-32 (the .zip polynomial), so stored entries are checked on every build.
uint32_t crc32_update(uint32_t crc, unsigned char const *p, size_t n)
{
    struct Table {
        uint32_t v[256];
        Table()
        {
            for (uint32_t i = 0; i < 256; ++i) {
                uint32_t c = i;
                for (int k = 0; k < 8; ++k) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
                v[i] = c;
            }
        }
    };
    static const Table table;
    crc = ~crc;
    for (size_t i = 0; i < n; ++i) crc = table.v[(crc ^ p[i]) & 0xFF] ^ (crc >> 8);
    return ~crc;
}


constexpr uint32_t kLocal = 0x04034b50u;
constexpr uint32_t kCentral = 0x02014b50u;
constexpr uint32_t kEnd = 0x06054b50u;
constexpr size_t kChunk = 64 * 1024;

// S_IFMT and friends (sys/stat.h's values; kept here so the reader stays host-tested anywhere).
constexpr uint32_t kTypeMask = 0170000u;
constexpr uint32_t kTypeDir = 0040000u;
constexpr uint32_t kTypeReg = 0100000u;
constexpr uint32_t kTypeLink = 0120000u;

uint16_t rd16(unsigned char const *p) { return (uint16_t)(p[0] | p[1] << 8); }
uint32_t rd32(unsigned char const *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

struct Directory {
    uint64_t at = 0;
    uint64_t size = 0;
    uint32_t entries = 0;
};

struct Entry {
    std::string name;   // normalized (mod_archive.hpp)
    uint64_t compressed = 0;
    uint64_t uncompressed = 0;
    uint64_t local = 0;
    uint32_t crc = 0;
    uint16_t method = 0;
    bool dir = false;
};

// The end of central directory record: its position and the directory it
// names. The tail is the only part held in memory (at most 64 KiB + 22).
bool read_end(ArchiveSource &source, Directory &dir, std::string &why)
{
    uint64_t file_size = source.size();
    if (file_size < 22) {
        why = "the file is too short to be a .zip";
        return false;
    }
    size_t tail_len = (size_t)std::min<uint64_t>(file_size, 22 + 65535);
    std::vector<unsigned char> tail(tail_len);
    if (!source.read_at(file_size - tail_len, tail.data(), tail_len)) {
        why = "the end of the archive cannot be read";
        return false;
    }
    size_t end = std::string::npos;
    for (size_t i = tail_len - 22 + 1; i-- > 0;) {
        if (rd32(&tail[i]) != kEnd) continue;
        if (i + 22 + rd16(&tail[i + 20]) > tail_len) continue;   // a comment past the file
        end = i;
        break;
    }
    if (end == std::string::npos) {
        why = "not a .zip file (no directory record)";
        return false;
    }
    unsigned char const *p = &tail[end];
    if (rd16(p + 4) != 0 || rd16(p + 6) != 0) {
        why = "a multi-disk archive is not supported";
        return false;
    }
    dir.entries = rd16(p + 10);
    dir.size = rd32(p + 12);
    dir.at = rd32(p + 16);
    if (dir.entries == 0xFFFF || dir.size == 0xFFFFFFFFu || dir.at == 0xFFFFFFFFu) {
        why = "a ZIP64 archive is not supported";
        return false;
    }
    if (rd16(p + 8) != dir.entries) {
        why = "the directory record is inconsistent";
        return false;
    }
    if (dir.at > file_size || dir.size > file_size - dir.at) {
        why = "the directory lies outside the archive";
        return false;
    }
    if (dir.entries == 0) {
        why = "the archive is empty";
        return false;
    }
    return true;
}

// Reads every central directory entry in order and hands it to visit; false
// stops the walk (why set). Finder's __MACOSX entries are left out here, as
// both passes must agree on the entries.
bool walk_entries(ArchiveSource &source, Directory const &dir, ArchiveLimits const &limits,
                  std::function<bool(Entry const &, std::string &why)> const &visit, std::string &why)
{
    uint64_t at = dir.at;
    uint64_t end = dir.at + dir.size;
    for (uint32_t i = 0; i < dir.entries; ++i) {
        unsigned char h[46];
        if (at + 46 > end || !source.read_at(at, h, 46)) {
            why = "the archive's directory is truncated";
            return false;
        }
        if (rd32(h) != kCentral) {
            why = "the archive's directory is damaged";
            return false;
        }
        uint16_t flags = rd16(h + 8);
        uint16_t method = rd16(h + 10);
        uint32_t crc = rd32(h + 16);
        uint64_t compressed = rd32(h + 20);
        uint64_t uncompressed = rd32(h + 24);
        uint16_t name_len = rd16(h + 28);
        uint16_t extra_len = rd16(h + 30);
        uint16_t comment_len = rd16(h + 32);
        uint32_t external = rd32(h + 38);
        uint64_t local = rd32(h + 42);
        at += 46;
        if (name_len == 0 || name_len > 4096 || at + name_len + extra_len + comment_len > end) {
            why = "an entry has an unusable path";
            return false;
        }
        std::string raw(name_len, '\0');
        if (!source.read_at(at, &raw[0], name_len)) {
            why = "the archive's directory is truncated";
            return false;
        }
        at += name_len + extra_len + comment_len;
        if (raw.compare(0, 9, "__MACOSX/") == 0) continue;   // Finder's resource forks
        if (flags & 1) {
            why = "the archive is encrypted";
            return false;
        }
        if (method != 0 && method != 8) {
            why = "an entry uses an unsupported compression";
            return false;
        }
        if (compressed == 0xFFFFFFFFu || uncompressed == 0xFFFFFFFFu || local == 0xFFFFFFFFu) {
            why = "a ZIP64 archive is not supported";
            return false;
        }
        Entry e;
        if (!normalize_entry_name(raw, e.name, limits.max_path)) {
            why = "an entry has an unusable path";
            return false;
        }
        e.compressed = compressed;
        e.uncompressed = uncompressed;
        e.local = local;
        e.crc = crc;
        e.method = method;
        e.dir = raw.back() == '/' || raw.back() == '\\';
        uint32_t type = (external >> 16) & kTypeMask;
        if (type == kTypeLink) {
            why = "the archive holds a link: " + e.name;
            return false;
        }
        if (type == kTypeDir) e.dir = true;
        else if (type != 0 && type != kTypeReg) {
            why = "the archive holds a special file: " + e.name;
            return false;
        }
        if (!visit(e, why)) return false;
    }
    if (at != end) {
        why = "the archive's directory has trailing data";
        return false;
    }
    return true;
}

// Writes one entry's data streaming, checking the declared size and CRC-32.
bool extract_entry(ArchiveSource &source, ArchiveSink &sink, Entry const &e, std::string const &archive_name,
                   uint64_t max_path, uint64_t done, uint64_t total, uint64_t &written_out, std::string &why,
                   bool &cancelled)
{
    unsigned char local[30];
    if (e.local + 30 > source.size() || !source.read_at(e.local, local, 30) || rd32(local) != kLocal) {
        why = "the entry's local header is missing: " + e.name;
        return false;
    }
    if (rd16(local + 6) & 1) {
        why = "the archive is encrypted";
        return false;
    }
    uint16_t name_len = rd16(local + 26), extra_len = rd16(local + 28);
    uint64_t data_at = e.local + 30 + name_len + extra_len;
    if (data_at > source.size() || e.compressed > source.size() - data_at) {
        why = "the entry is truncated: " + e.name;
        return false;
    }
    if (name_len) {
        std::string local_name(name_len, '\0');
        std::string normalized;
        if (!source.read_at(e.local + 30, &local_name[0], name_len)
            || !normalize_entry_name(local_name, normalized, max_path) || normalized != archive_name) {
            why = "an entry's name differs from the directory: " + e.name;
            return false;
        }
    }
    if (!sink.open_file(e.name, e.uncompressed)) {
        why = "cannot create the file: " + e.name;
        return false;
    }
    std::vector<unsigned char> in(kChunk), out(kChunk);
    uint64_t written = 0;
    uint32_t crc = 0;
    bool ok = true;
    if (e.method == 0) {
        if (e.compressed != e.uncompressed) {
            ok = false;
            why = "a stored entry has two sizes: " + e.name;
        }
        uint64_t left = e.compressed, off = data_at;
        while (ok && left) {
            size_t n = (size_t)std::min<uint64_t>(left, kChunk);
            if (!source.read_at(off, in.data(), n)) {
                ok = false;
                why = "the entry is truncated: " + e.name;
                break;
            }
            if (!sink.write(in.data(), n)) {
                ok = false;
                why = "cannot write the file: " + e.name;
                break;
            }
            crc = crc32_update(crc, in.data(), n);
            off += n;
            left -= n;
            written += n;
            sink.progress(done + written, total);
            if (sink.cancelled()) {
                ok = false;
                cancelled = true;
                why = "cancelled";
                break;
            }
        }
    } else {
#ifdef RA2_MODS_ZLIB
        z_stream z;
        std::memset(&z, 0, sizeof z);
        if (inflateInit2(&z, -15) != Z_OK) {
            sink.abort_file();
            why = "cannot start decompression";
            return false;
        }
        uint64_t left = e.compressed, off = data_at;
        int zr = Z_OK;
        while (ok && zr != Z_STREAM_END) {
            if (z.avail_in == 0 && left) {
                size_t n = (size_t)std::min<uint64_t>(left, kChunk);
                if (!source.read_at(off, in.data(), n)) {
                    ok = false;
                    why = "the entry is truncated: " + e.name;
                    break;
                }
                off += n;
                left -= n;
                z.next_in = in.data();
                z.avail_in = (uInt)n;
            }
            z.next_out = out.data();
            z.avail_out = (uInt)out.size();
            zr = inflate(&z, Z_NO_FLUSH);
            if (zr != Z_OK && zr != Z_STREAM_END) {
                ok = false;
                why = "the entry is damaged: " + e.name;
                break;
            }
            size_t produced = out.size() - z.avail_out;
            if (produced) {
                if (written + produced > e.uncompressed) {
                    ok = false;
                    why = "an entry is larger than declared: " + e.name;
                    break;
                }
                crc = crc32_update(crc, out.data(), produced);
                if (!sink.write(out.data(), produced)) {
                    ok = false;
                    why = "cannot write the file: " + e.name;
                    break;
                }
                written += produced;
                sink.progress(done + written, total);
            }
            if (sink.cancelled()) {
                ok = false;
                cancelled = true;
                why = "cancelled";
                break;
            }
            if (zr == Z_OK && z.avail_in == 0 && left == 0 && produced == 0) {
                ok = false;
                why = "the entry is truncated: " + e.name;
                break;
            }
        }
        inflateEnd(&z);
        if (ok && zr != Z_STREAM_END) {
            ok = false;
            why = "the entry is damaged: " + e.name;
        }
#else
        ok = false;
        why = "the archive uses compression this build cannot read: " + e.name;
#endif
    }
    if (ok && written != e.uncompressed) {
        ok = false;
        why = "an entry is shorter than declared: " + e.name;
    }
    if (ok && crc != e.crc) {
        ok = false;
        why = "an entry's checksum does not match: " + e.name;
    }
    if (!ok) {
        sink.abort_file();
        written_out = written;
        return false;
    }
    if (!sink.close_file()) {
        why = "cannot finish the file: " + e.name;
        written_out = written;
        return false;
    }
    written_out = written;
    return true;
}

}  // namespace

ExtractResult extract_zip(ArchiveSource &source, ArchiveSink &sink, ArchiveLimits limits)
{
    ExtractResult result;
    uint64_t files = 0, bytes = 0;
    auto stop = [&](std::string why) {
        result.ok = false;
        result.why = std::move(why);
        result.files = files;
        result.bytes = bytes;
        return result;
    };
    if (source.size() > limits.max_zip) return stop("the archive is larger than the import allows");
    Directory dir;
    std::string why;
    if (!read_end(source, dir, why)) return stop(why);

    // First pass: the budget, and whether one top folder holds everything.
    ArchiveBudget budget;
    budget.limits = limits;
    std::string top;
    bool one_top = true;
    bool has_content = false;
    if (!walk_entries(source, dir, limits, [&](Entry const &e, std::string &entry_why) {
            if (!budget.add(e.name, e.compressed, e.uncompressed, entry_why, e.dir)) return false;
            size_t slash = e.name.find('/');
            if (slash == std::string::npos) {
                one_top = false;
            } else {
                std::string first = e.name.substr(0, slash);
                if (!top.empty() && first != top) one_top = false;
                top = first;
                has_content = true;
            }
            return true;
        }, why))
        return stop(why);
    one_top = one_top && has_content && !top.empty();
    uint64_t total = budget.total;
    uint64_t free = sink.free_bytes();
    if (free && free < total + limits.free_reserve)
        return stop("not enough free space: the mod needs " + std::to_string(total + limits.free_reserve)
                    + " bytes, " + std::to_string(free) + " are free");

    // Second pass: stream each entry into the sink.
    sink.progress(0, total);
    uint64_t done = 0;
    bool cancelled = false;
    if (!walk_entries(source, dir, limits, [&](Entry const &e, std::string &entry_why) {
            if (sink.cancelled()) {
                cancelled = true;
                entry_why = "cancelled";
                return false;
            }
            std::string name = e.name;
            if (one_top && name.size() > top.size()) name = name.substr(top.size() + 1);
            else if (one_top) name.clear();   // the top folder's own entry
            if (name.empty()) return true;
            Entry out = e;
            out.name = name;
            if (e.dir) {
                if (!sink.make_dir(name)) {
                    entry_why = "cannot make the folder: " + name;
                    return false;
                }
                return true;
            }
            uint64_t written = 0;
            bool entry_cancelled = false;
            if (!extract_entry(source, sink, out, e.name, limits.max_path, done, total, written, entry_why,
                               entry_cancelled)) {
                cancelled = entry_cancelled;
                return false;
            }
            ++files;
            bytes += written;
            done += e.uncompressed;
            return true;
        }, why)) {
        result.cancelled = cancelled;
        return stop(why);
    }
    result.ok = true;
    result.files = files;
    result.bytes = bytes;
    return result;
}

}  // namespace mods
