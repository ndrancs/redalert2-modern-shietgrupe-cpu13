// SPDX-License-Identifier: GPL-3.0-or-later
// Synthetic .zip files for the mod import tests: tiny archives built in
// memory (stored and deflated entries, and the malformed shapes the reader
// must refuse). Header-only; the tests that include it link zlib.
#pragma once

#include <cstring>
#include <cstdint>
#include <string>

#include <zlib.h>

namespace zipfixture {

inline void put16(std::string &s, uint16_t v)
{
    s += (char)(v & 0xFF);
    s += (char)(v >> 8);
}
inline void put32(std::string &s, uint32_t v)
{
    for (int i = 0; i < 4; ++i) s += (char)((v >> (8 * i)) & 0xFF);
}

inline std::string deflate_raw(std::string const &in)
{
    z_stream z;
    std::memset(&z, 0, sizeof z);
    deflateInit2(&z, 6, Z_DEFLATED, -15, 8, Z_DEFAULT_STRATEGY);
    std::string out;
    out.resize(in.size() + in.size() / 100 + 64);
    z.next_in = (Bytef *)in.data();
    z.avail_in = (uInt)in.size();
    z.next_out = (Bytef *)&out[0];
    z.avail_out = (uInt)out.size();
    deflate(&z, Z_FINISH);
    out.resize(z.total_out);
    deflateEnd(&z);
    return out;
}

// What one entry should look like: by default an ordinary stored file.
struct AddOpts {
    bool deflate = false;
    uint16_t flags = 0;
    uint32_t external = 0;
    int crc_delta = 0;
    long long declared_size = -1;
    int method = -1;
    std::string local_name;
};

inline AddOpts deflated()
{
    AddOpts o;
    o.deflate = true;
    return o;
}
inline AddOpts deflatedDeclared(long long size)
{
    AddOpts o;
    o.deflate = true;
    o.declared_size = size;
    return o;
}
inline AddOpts special(uint32_t mode)
{
    AddOpts o;
    o.external = mode << 16;
    return o;
}
inline AddOpts badCrc()
{
    AddOpts o;
    o.crc_delta = 1;
    return o;
}
inline AddOpts flagged(uint16_t flags)
{
    AddOpts o;
    o.flags = flags;
    return o;
}
inline AddOpts method(int m)
{
    AddOpts o;
    o.method = m;
    return o;
}
inline AddOpts localName(std::string const &name)
{
    AddOpts o;
    o.local_name = name;
    return o;
}

struct ZipBuilder {
    std::string body;
    std::string central;
    uint32_t count = 0;

    void add(std::string const &name, std::string const &data, AddOpts const &o = AddOpts())
    {
        std::string stored = o.deflate ? deflate_raw(data) : data;
        uint16_t method = o.method >= 0 ? (uint16_t)o.method : (o.deflate ? 8 : 0);
        uint32_t crc = (uint32_t)crc32(0, (Bytef const *)data.data(), (uInt)data.size()) + (uint32_t)o.crc_delta;
        uint32_t size = o.declared_size >= 0 ? (uint32_t)o.declared_size : (uint32_t)data.size();
        uint32_t local = (uint32_t)body.size();
        std::string local_name = o.local_name.empty() ? name : o.local_name;
        put32(body, 0x04034b50u);
        put16(body, 20);
        put16(body, o.flags);
        put16(body, method);
        put16(body, 0);
        put16(body, 0);
        put32(body, crc);
        put32(body, (uint32_t)stored.size());
        put32(body, size);
        put16(body, (uint16_t)local_name.size());
        put16(body, 0);
        body += local_name;
        body += stored;

        put32(central, 0x02014b50u);
        put16(central, (3 << 8) | 20);   // made by: Unix
        put16(central, 20);
        put16(central, o.flags);
        put16(central, method);
        put16(central, 0);
        put16(central, 0);
        put32(central, crc);
        put32(central, (uint32_t)stored.size());
        put32(central, size);
        put16(central, (uint16_t)name.size());
        put16(central, 0);
        put16(central, 0);
        put16(central, 0);
        put16(central, 0);
        put32(central, o.external);
        put32(central, local);
        central += name;
        ++count;
    }

    std::string finish() const
    {
        std::string out = body + central;
        put32(out, 0x06054b50u);
        put16(out, 0);
        put16(out, 0);
        put16(out, (uint16_t)count);
        put16(out, (uint16_t)count);
        put32(out, (uint32_t)central.size());
        put32(out, (uint32_t)body.size());
        put16(out, 0);
        return out;
    }
};

}  // namespace zipfixture
