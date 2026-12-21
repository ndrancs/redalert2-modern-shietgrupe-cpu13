// SPDX-License-Identifier: GPL-3.0-or-later
#include "ra2port/mix_reader.hpp"

#include <algorithm>
#include <cctype>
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
    if (!std::is_sorted(entries.begin(), entries.end(), [](MixEntry const &a, MixEntry const &b) { return a.crc < b.crc; }))
        return fail("MIX entries are not CRC-sorted");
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
    // Engine uppercases the requested basename before CRCEngine(name, strlen(name)).
    std::uint32_t crc = 0xffffffffu;
    for (unsigned char c : name) {
        c = static_cast<unsigned char>(std::toupper(c));
        crc ^= c;
        for (int i = 0; i < 8; ++i) crc = (crc >> 1) ^ ((crc & 1) ? 0xedb88320u : 0u);
    }
    return crc ^ 0xffffffffu;
}

MixEntry const *MixReader::find_name(std::string const &name) const { return find(filename_crc(name)); }
} // namespace ra2port
