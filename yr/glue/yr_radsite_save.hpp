// SPDX-License-Identifier: GPL-3.0-or-later
// Persistence of the RadSite extension's per-site type and per-cell levels
// (Phobos RadSiteExt::Type and CellExt::RadLevel) as a second, self-describing
// section of the extension save block (yr_ext_save.hpp). Sites are keyed by the
// engine's stable AbstractClass id (Fetch_ID), never by pointer; cells are keyed
// by their coordinates, which survive a load. The type is a name resolved
// against the RadType registry on load.
//
// Section payload (little-endian, after the shared header):
//   u32 site count
//   per site: u32 id; u16 type name length, bytes; u32 cell count
//     per cell: i32 x; i32 y; i32 level
//
// Pure C++ (no game headers), host-tested by tests/yr_radsite_test.cpp.
#pragma once

#include <cstddef>
#include <cstdint>
#include <set>
#include <string>
#include <vector>

#include "yr_ext_save.hpp"

namespace yr_ext {

// The RadSite section of the block. Its own profile: a stream from another
// layout is rejected instead of misread, independently of the techno section.
inline constexpr SaveProfile kRadSiteProfile{2, 1};

struct SavedRadCell {
    int x = 0;
    int y = 0;
    int level = 0;
};

struct SavedRadSite {
    std::uint32_t id = 0;
    std::string type;
    std::vector<SavedRadCell> cells;
};

struct SavedRadSites {
    std::vector<SavedRadSite> sites;
};

inline SaveError encode_radsites(SavedRadSites const &state, std::vector<std::uint8_t> &out,
                                 SaveLimits const &limits = SaveLimits{})
{
    out.clear();
    if (state.sites.size() > limits.max_objects || state.sites.size() > 0xFFFFFFFFu) return SaveError::object_limit;

    detail::SaveWriter payload;
    payload.u32((std::uint32_t)state.sites.size());
    for (SavedRadSite const &site : state.sites) {
        if (site.type.empty()) return SaveError::bad_value;
        if (site.type.size() > limits.max_name || site.type.size() > 0xFFFFu) return SaveError::name_limit;
        if (site.cells.size() > limits.max_objects || site.cells.size() > 0xFFFFFFFFu) return SaveError::object_limit;
        payload.u32(site.id);
        payload.name(site.type);
        payload.u32((std::uint32_t)site.cells.size());
        for (SavedRadCell const &cell : site.cells) {
            if (cell.level < 0) return SaveError::bad_value;
            payload.i32(cell.x);
            payload.i32(cell.y);
            payload.i32(cell.level);
        }
    }

    detail::SaveWriter header;
    header.u32(kSaveMagic);
    header.u16(kSaveContainerVersion);
    header.u16(kRadSiteProfile.id);
    header.u16(kRadSiteProfile.revision);
    header.u16(0);
    header.u32((std::uint32_t)payload.bytes().size());
    std::uint32_t sum = crc32(header.bytes().data(), header.bytes().size());
    sum = crc32(payload.bytes().data(), payload.bytes().size(), sum);
    header.u32(sum);
    out = header.bytes();
    out.insert(out.end(), payload.bytes().begin(), payload.bytes().end());
    return SaveError::none;
}

inline SaveError decode_radsites(std::uint8_t const *data, std::size_t size, SavedRadSites &out,
                                 SaveLimits const &limits = SaveLimits{})
{
    if (!data && size) return SaveError::truncated;
    if (size < kSaveHeaderSize) return SaveError::truncated;

    detail::SaveReader header(data, size);
    std::uint32_t magic = 0;
    std::uint16_t container = 0, profile_id = 0, revision = 0, flags = 0;
    std::uint32_t payload_size = 0, checksum = 0;
    header.u32(magic);
    header.u16(container);
    header.u16(profile_id);
    header.u16(revision);
    header.u16(flags);
    header.u32(payload_size);
    header.u32(checksum);
    if (magic != kSaveMagic) return SaveError::bad_magic;
    if (container != kSaveContainerVersion) return SaveError::container_version;
    if (profile_id != kRadSiteProfile.id) return SaveError::profile;
    if (revision != kRadSiteProfile.revision) return SaveError::profile_revision;
    if (flags != 0) return SaveError::bad_flags;
    if (payload_size > limits.max_stream) return SaveError::stream_limit;
    if (header.remaining() < payload_size) return SaveError::truncated;
    if (header.remaining() > payload_size) return SaveError::trailing_data;
    std::uint32_t actual = crc32(data, kSaveHeaderSize - 4);
    actual = crc32(data + kSaveHeaderSize, payload_size, actual);
    if (actual != checksum) return SaveError::checksum;

    detail::SaveReader payload(data + kSaveHeaderSize, payload_size);
    SavedRadSites result;
    std::uint32_t count = 0;
    if (!payload.u32(count)) return SaveError::truncated;
    if (count > limits.max_objects) return SaveError::object_limit;
    result.sites.reserve(count);
    std::set<std::uint32_t> ids;
    for (std::uint32_t i = 0; i < count; ++i) {
        SavedRadSite site;
        if (!payload.u32(site.id)) return SaveError::truncated;
        if (!ids.insert(site.id).second) return SaveError::duplicate_id;
        SaveError error = payload.name(site.type, limits.max_name);
        if (error != SaveError::none) return error;
        std::uint32_t cells = 0;
        if (!payload.u32(cells)) return SaveError::truncated;
        if (cells > limits.max_objects) return SaveError::object_limit;
        site.cells.reserve(cells);
        for (std::uint32_t c = 0; c < cells; ++c) {
            SavedRadCell cell;
            if (!payload.i32(cell.x) || !payload.i32(cell.y) || !payload.i32(cell.level)) return SaveError::truncated;
            if (cell.level < 0) return SaveError::bad_value;
            site.cells.push_back(cell);
        }
        result.sites.push_back(std::move(site));
    }
    if (!payload.at_end()) return SaveError::trailing_data;
    out = std::move(result);
    return SaveError::none;
}

inline SaveError decode_radsites(std::vector<std::uint8_t> const &stream, SavedRadSites &out,
                                 SaveLimits const &limits = SaveLimits{})
{
    return decode_radsites(stream.data(), stream.size(), out, limits);
}

}  // namespace yr_ext
