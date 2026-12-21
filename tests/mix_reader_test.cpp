// SPDX-License-Identifier: GPL-3.0-or-later
#include "ra2port/mix_reader.hpp"
#include <cstdio>
#include <vector>

static void put16(std::vector<unsigned char>& b, unsigned v) { b.push_back(v); b.push_back(v >> 8); }
static void put32(std::vector<unsigned char>& b, unsigned v) { for (int i=0;i<4;++i) b.push_back(v >> (8*i)); }
static int failed = 0;
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr,"FAIL %s:%d: %s\n",__FILE__,__LINE__,#x); ++failed; } } while(0)

int main() {
    using namespace ra2port;
    CHECK(MixReader::filename_crc("rulesmd.ini") == 0x1f674573u);
    CHECK(MixReader::filename_crc("rulesmd.ini") == MixReader::filename_crc("RULESMD.INI"));
    std::vector<unsigned char> b;
    put16(b, 2); put32(b, 5);
    put32(b, 10); put32(b, 0); put32(b, 2);
    put32(b, 20); put32(b, 2); put32(b, 3);
    b.insert(b.end(), {'a','b','c','d','e'});
    MixReader r; std::string error;
    CHECK(r.open(b, &error)); CHECK(r.data_start() == 30);
    CHECK(r.find(20) && r.find(20)->offset == 2 && r.find(20)->size == 3);
    CHECK(!r.find(99));
    auto malformed = b; malformed[22] = 9; CHECK(!r.open(malformed, &error)); // second entry offset exceeds payload
    malformed = b; malformed.pop_back(); CHECK(!r.open(malformed, &error));
    malformed = b; malformed[6] = 30; CHECK(!r.open(malformed, &error)); // unsorted table
    if (failed) return 1;
    std::puts("MIX reader: all checks passed"); return 0;
}
