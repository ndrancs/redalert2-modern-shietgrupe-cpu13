// SPDX-License-Identifier: GPL-3.0-or-later
// Streaming archive extraction for the mod importer (PLANTOMODS M3): the
// archive is read from a seekable source in bounded chunks and decompressed
// straight into a sink, so neither the archive nor one entry is ever held in
// memory whole. The sink owns the filesystem; mod_import.cpp implements it
// with directory file descriptors that never follow a link. Host tests
// (tests/mod_extract_test.cpp) use an in-memory sink and synthetic archives.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

#include "mod_archive.hpp"

namespace mods {

// The archive's bytes, random access (a file on the device: mod_import.cpp).
class ArchiveSource {
public:
    virtual ~ArchiveSource() = default;
    virtual uint64_t size() const = 0;
    // Exactly len bytes at offset; false on a short read or past the end.
    virtual bool read_at(uint64_t offset, void *out, size_t len) = 0;
};

// Where the entries go. Paths are relative, '/'-separated and already
// normalized (mod_archive.hpp). open_file must create the missing parent
// folders and create the file exclusively (never replacing or following an
// existing one); a failed extraction calls abort_file for the entry it opened.
class ArchiveSink {
public:
    virtual ~ArchiveSink() = default;
    virtual bool make_dir(std::string const &path) = 0;
    virtual bool open_file(std::string const &path, uint64_t declared_size) = 0;
    virtual bool write(void const *data, size_t len) = 0;
    virtual bool close_file() = 0;
    virtual void abort_file() {}
    // Bytes free where the entries go (0: unknown).
    virtual uint64_t free_bytes() const { return 0; }
    virtual void progress(uint64_t done, uint64_t total)
    {
        (void)done;
        (void)total;
    }
    virtual bool cancelled() const { return false; }
};

struct ExtractResult {
    bool ok = false;
    bool cancelled = false;
    std::string why;
    uint64_t files = 0;
    uint64_t bytes = 0;
};

// Extracts a .zip (stored and deflated entries; not ZIP64, encrypted or
// multi-disk) into the sink, enforcing the budget entry by entry and the
// archive's own CRC-32 and sizes while streaming. One top folder holding
// everything is stripped (a zipped mod folder). Links, devices and special
// entries are refused. On failure the sink may hold partial entries: the
// caller removes the staging area it owns.
ExtractResult extract_zip(ArchiveSource &source, ArchiveSink &sink, ArchiveLimits limits = ArchiveLimits());

}  // namespace mods
