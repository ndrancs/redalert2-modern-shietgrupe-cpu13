// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace ra2port {

struct MixEntry { std::uint32_t crc, offset, size; };

// Bounded reader for the unencrypted legacy MIX layout used by MixFileClass.
// Offsets are relative to the payload immediately after the entry table.
class MixReader {
public:
    bool open(std::vector<std::uint8_t> bytes, std::string *error = nullptr);
    MixEntry const *find(std::uint32_t crc) const;
    static std::uint32_t filename_crc(std::string const &name);
    MixEntry const *find_name(std::string const &name) const;
    static bool file_name_index(std::string const &path, std::vector<std::uint32_t> *crcs);
    // Check the name table of a legacy MIX on disk without loading its payload.
    // This keeps map-catalog probes cheap even when the archive contains gigabytes
    // of art and audio. Unsupported or malformed archives return false.
    static bool file_contains_name(std::string const &path, std::string const &name);
    std::vector<std::uint8_t> const &bytes() const { return bytes_; }
    std::size_t data_start() const { return data_start_; }

private:
    std::vector<std::uint8_t> bytes_;
    std::vector<MixEntry> entries_;
    std::size_t data_start_ = 0;
};

} // namespace ra2port
