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
    std::vector<std::uint8_t> const &bytes() const { return bytes_; }
    std::size_t data_start() const { return data_start_; }

private:
    std::vector<std::uint8_t> bytes_;
    std::vector<MixEntry> entries_;
    std::size_t data_start_ = 0;
};

} // namespace ra2port
