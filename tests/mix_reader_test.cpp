// SPDX-License-Identifier: GPL-3.0-or-later
#include "ra2port/mix_reader.hpp"
#include <cstdio>
#include <fstream>
#include <vector>
#include <unistd.h>

static void put16(std::vector<unsigned char>& b, unsigned v) { b.push_back(v); b.push_back(v >> 8); }
static void put32(std::vector<unsigned char>& b, unsigned v) { for (int i=0;i<4;++i) b.push_back(v >> (8*i)); }
static int failed = 0;
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr,"FAIL %s:%d: %s\n",__FILE__,__LINE__,#x); ++failed; } } while(0)

int main() {
    using namespace ra2port;
    CHECK(MixReader::filename_crc("rulesmd.ini") == 0x8218f9f4u);
    CHECK(MixReader::filename_crc("rulesmd.ini") == MixReader::filename_crc("RULESMD.INI"));
    CHECK(MixReader::filename_crc("artmd.ini") == 0x5b47d8d5u);
    CHECK(MixReader::filename_crc("ab.map") == 0xb2bd8398u);
    std::vector<unsigned char> b;
    put16(b, 2); put32(b, 5);
    put32(b, 20); put32(b, 0); put32(b, 2);
    put32(b, MixReader::filename_crc("RULESMD.INI")); put32(b, 2); put32(b, 3);
    b.insert(b.end(), {'a','b','c','d','e'});
    MixReader r; std::string error;
    CHECK(r.open(b, &error)); CHECK(r.data_start() == 30);
    CHECK(r.find(20) && r.find(20)->offset == 0 && r.find(20)->size == 2);
    CHECK(r.find(MixReader::filename_crc("rulesmd.ini"))
          && r.find(MixReader::filename_crc("rulesmd.ini"))->offset == 2);
    CHECK(!r.find(99));
    char path[96];
    std::snprintf(path, sizeof path, "/tmp/ra2-mix-reader-%ld.mix", (long)getpid());
    { std::ofstream file(path, std::ios::binary); file.write(reinterpret_cast<char const *>(b.data()), b.size()); }
    CHECK(MixReader::file_contains_name(path, "RULESMD.INI"));
    CHECK(!MixReader::file_contains_name(path, "MISSING.MAP"));
    std::remove(path);
    std::vector<unsigned char> v2;
    put32(v2, 0); put16(v2, 2); put32(v2, 1);
    put32(v2, 0x8218f9f4u); put32(v2, 0); put32(v2, 0);
    put32(v2, 0x61526aaeu); put32(v2, 0); put32(v2, 1); v2.push_back(1);
    std::snprintf(path, sizeof path, "/tmp/ra2-mix-reader-v2-%ld.mix", (long)getpid());
    { std::ofstream file(path, std::ios::binary); file.write(reinterpret_cast<char const *>(v2.data()), v2.size()); }
    CHECK(MixReader::file_contains_name(path, "MapsMO\\Standard\\archive_map.map"));
    CHECK(!MixReader::file_contains_name(path, "NOT_IN_ARCHIVE.MAP"));
    CHECK(!MixReader::file_contains_name(path, "rulesmd.ini"));
    std::remove(path);
    std::snprintf(path, sizeof path, "/tmp/ra2-mix-reader-invalid-%ld.mix", (long)getpid());
    { std::ofstream file(path, std::ios::binary); file << "not a MIX archive"; }
    CHECK(!MixReader::file_contains_name(path, "RULESMD.INI"));
    std::remove(path);
    auto malformed = b; malformed[22] = 9; CHECK(!r.open(malformed, &error)); // second entry offset exceeds payload
    malformed = b; malformed.pop_back(); CHECK(!r.open(malformed, &error));
    malformed = b; malformed[6] = malformed[7] = malformed[8] = malformed[9] = 0xff;
    CHECK(!r.open(malformed, &error)); // unsorted table
    if (failed) return 1;
    std::puts("MIX reader: all checks passed"); return 0;
}
