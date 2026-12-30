// SPDX-License-Identifier: GPL-3.0-or-later
#include "ra2port/mix_reader.hpp"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <limits>

namespace ra2port {
namespace {
std::uint16_t u16(std::vector<std::uint8_t> const &b, std::size_t p) {
    return static_cast<std::uint16_t>(b[p] | (static_cast<unsigned>(b[p + 1]) << 8));
}
std::uint32_t u32(std::vector<std::uint8_t> const &b, std::size_t p) {
    return static_cast<std::uint32_t>(b[p]) | (static_cast<std::uint32_t>(b[p + 1]) << 8) |
        (static_cast<std::uint32_t>(b[p + 2]) << 16) | (static_cast<std::uint32_t>(b[p + 3]) << 24);
}
}

bool MixReader::open(std::vector<std::uint8_t> bytes, std::string *error) {
    auto fail = [&](char const *why) { if (error) *error = why; return false; };
    if (bytes.size() < 6) return fail("short legacy MIX header");
    std::size_t count = u16(bytes, 0);
    std::size_t data_size = u32(bytes, 2);
    if (count > (std::numeric_limits<std::size_t>::max() - 6) / 12) return fail("entry table overflow");
    std::size_t start = 6 + count * 12;
    if (start > bytes.size() || data_size > bytes.size() - start) return fail("truncated MIX table or payload");
    std::vector<MixEntry> entries;
    entries.reserve(count);
    for (std::size_t i = 0; i < count; ++i) {
        std::size_t p = 6 + i * 12;
        MixEntry e{u32(bytes, p), u32(bytes, p + 4), u32(bytes, p + 8)};
        if (e.offset > data_size || e.size > data_size - e.offset) return fail("entry outside MIX payload");
        entries.push_back(e);
    }
    auto by_crc = [](const MixEntry &a, const MixEntry &b) { return a.crc < b.crc; };
    if (!std::is_sorted(entries.begin(), entries.end(), by_crc)) {
        if (!std::is_sorted(entries.begin(), entries.end(), [](const MixEntry &a, const MixEntry &b) {
                return (a.crc ^ 0x80000000u) < (b.crc ^ 0x80000000u);
            })) return fail("MIX entries are not CRC-sorted");
        std::sort(entries.begin(), entries.end(), by_crc);
    }
    bytes_ = std::move(bytes); entries_ = std::move(entries); data_start_ = start;
    if (error) error->clear();
    return true;
}

MixEntry const *MixReader::find(std::uint32_t crc) const {
    auto it = std::lower_bound(entries_.begin(), entries_.end(), crc,
                               [](MixEntry const &e, std::uint32_t key) { return e.crc < key; });
    return it != entries_.end() && it->crc == crc ? &*it : nullptr;
}

std::uint32_t MixReader::filename_crc(std::string const &name) {
    // YR CRCEngine::Add_Padding (vendor/tibsun/code/crc.h) completes the last word.
    std::uint32_t crc = 0xffffffffu;
    auto feed = [&](unsigned char c) {
        crc ^= c;
        for (int i = 0; i < 8; ++i) crc = (crc >> 1) ^ ((crc & 1) ? 0xedb88320u : 0u);
    };
    for (unsigned char c : name) feed(static_cast<unsigned char>(std::toupper(c)));
    const auto tail = name.size() % 4;
    if (tail) {
        feed(static_cast<unsigned char>(tail));
        for (size_t i = tail + 1; i < 4; ++i)
            feed(static_cast<unsigned char>(std::toupper((unsigned char)name[name.size() - tail])));
    }
    return crc ^ 0xffffffffu;
}

MixEntry const *MixReader::find_name(std::string const &name) const { return find(filename_crc(name)); }

bool MixReader::file_contains_name(std::string const &path, std::string const &name) {
    std::vector<std::uint32_t> crcs;
    if (!file_name_index(path, &crcs)) return false;
    std::size_t slash = name.find_last_of("/\\");
    std::string basename = name.substr(slash == std::string::npos ? 0 : slash + 1);
    std::uint32_t wanted = filename_crc(basename);
    return std::find(crcs.begin(), crcs.end(), wanted) != crcs.end();
}

bool MixReader::file_name_index(std::string const &path, std::vector<std::uint32_t> *crcs) {
    if (!crcs) return false;
    crcs->clear();
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    in.seekg(0, std::ios::end);
    std::streamoff length = in.tellg();
    if (length < 6) return false;
    in.seekg(0, std::ios::beg);
    unsigned char header[10]{};
    if (!in.read(reinterpret_cast<char *>(header), 6)) return false;
    // MIX v2 starts with a 32-bit flags word. Accept zero or checksum-only
    // flags, then count and payload size; encrypted variants need a key and are
    // deliberately not treated as proof that an arbitrary map is present.
    bool v2 = length >= 10 && header[0] == 0 && header[1] == 0 && header[2] <= 1 && header[3] == 0;
    std::size_t header_size = v2 ? 10 : 6;
    if (v2 && !in.read(reinterpret_cast<char *>(header + 6), 4)) return false;
    std::size_t count = v2
        ? static_cast<std::size_t>(header[4] | (static_cast<unsigned>(header[5]) << 8))
        : static_cast<std::size_t>(header[0] | (static_cast<unsigned>(header[1]) << 8));
    std::size_t data_size = v2
        ? static_cast<std::size_t>(header[6]) | (static_cast<std::size_t>(header[7]) << 8) |
              (static_cast<std::size_t>(header[8]) << 16) | (static_cast<std::size_t>(header[9]) << 24)
        : static_cast<std::size_t>(header[2]) | (static_cast<std::size_t>(header[3]) << 8) |
              (static_cast<std::size_t>(header[4]) << 16) | (static_cast<std::size_t>(header[5]) << 24);
    if (count == 0 || count > (static_cast<std::size_t>(length) - header_size) / 12) return false;
    std::size_t data_start = header_size + count * 12;
    if (data_size > static_cast<std::size_t>(length) - data_start) return false;
    in.seekg(static_cast<std::streamoff>(header_size), std::ios::beg);
    std::uint32_t previous = 0;
    bool signed_order = true, unsigned_order = true;
    crcs->reserve(count);
    for (std::size_t i = 0; i < count; ++i) {
        unsigned char row[12];
        if (!in.read(reinterpret_cast<char *>(row), sizeof row)) return false;
        std::uint32_t crc = static_cast<std::uint32_t>(row[0]) | (static_cast<std::uint32_t>(row[1]) << 8) |
            (static_cast<std::uint32_t>(row[2]) << 16) | (static_cast<std::uint32_t>(row[3]) << 24);
        std::uint32_t offset = static_cast<std::uint32_t>(row[4]) | (static_cast<std::uint32_t>(row[5]) << 8) |
            (static_cast<std::uint32_t>(row[6]) << 16) | (static_cast<std::uint32_t>(row[7]) << 24);
        std::uint32_t size = static_cast<std::uint32_t>(row[8]) | (static_cast<std::uint32_t>(row[9]) << 8) |
            (static_cast<std::uint32_t>(row[10]) << 16) | (static_cast<std::uint32_t>(row[11]) << 24);
        if (i) {
            signed_order &= (crc ^ 0x80000000u) >= (previous ^ 0x80000000u);
            unsigned_order &= crc >= previous;
        }
        if ((!signed_order && !unsigned_order) || offset > data_size || size > data_size - offset) return false;
        previous = crc;
        if (size) crcs->push_back(crc);
    }
    return true;
}
} // namespace ra2port
