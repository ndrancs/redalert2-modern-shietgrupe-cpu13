// SPDX-License-Identifier: GPL-3.0-or-later
// Host regression test for the streaming mod archive reader (mod_extract.hpp,
// mod_archive.hpp): synthetic .zip files built in memory, an in-memory sink,
// and the safety rules the importer relies on - bounded memory use, CRC and
// size checks, path containment, collisions, links, budgets, cancellation.
// CI compiles it with g++ and -lz.
#include "mod_archive.hpp"
#include "mod_extract.hpp"
#include "zip_fixture.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <vector>


namespace {

int failures = 0;
#define CHECK(condition)                                                                 \
    do {                                                                                 \
        if (!(condition)) {                                                              \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition);     \
            ++failures;                                                                  \
        }                                                                                \
    } while (0)

using zipfixture::AddOpts;
using zipfixture::ZipBuilder;
using zipfixture::badCrc;
using zipfixture::deflate_raw;
using zipfixture::deflated;
using zipfixture::deflatedDeclared;
using zipfixture::flagged;
using zipfixture::localName;
using zipfixture::method;
using zipfixture::special;

struct MemSource : mods::ArchiveSource {
    std::string data;
    uint64_t max_read = 0;
    uint64_t size() const override { return data.size(); }
    bool read_at(uint64_t off, void *out, size_t len) override
    {
        if (off > data.size() || len > data.size() - off) return false;
        max_read = std::max<uint64_t>(max_read, len);
        std::memcpy(out, data.data() + off, len);
        return true;
    }
};

struct MemSink : mods::ArchiveSink {
    std::map<std::string, std::string> files;
    std::set<std::string> dirs;
    std::string open_name, open_data;
    bool is_open = false;
    uint64_t free = 0;
    uint64_t max_write = 0;
    uint64_t progress_done = 0, progress_total = 0;
    bool cancel = false;
    bool cancelled_ = false;
    int aborted = 0;

    bool make_dir(std::string const &path) override
    {
        dirs.insert(path);
        return true;
    }
    bool open_file(std::string const &path, uint64_t) override
    {
        if (is_open || files.count(path)) return false;
        open_name = path;
        open_data.clear();
        is_open = true;
        return true;
    }
    bool write(void const *data, size_t len) override
    {
        if (!is_open) return false;
        max_write = std::max<uint64_t>(max_write, len);
        open_data.append((char const *)data, len);
        return true;
    }
    bool close_file() override
    {
        if (!is_open) return false;
        files[open_name] = open_data;
        is_open = false;
        return true;
    }
    void abort_file() override
    {
        is_open = false;
        ++aborted;
    }
    uint64_t free_bytes() const override { return free; }
    void progress(uint64_t done, uint64_t total) override
    {
        progress_done = done;
        progress_total = total;
        if (cancel) cancelled_ = true;
    }
    bool cancelled() const override { return cancelled_; }
};

mods::ExtractResult run(std::string const &zip, MemSink &sink, mods::ArchiveLimits limits = mods::ArchiveLimits(),
                        MemSource *source_out = nullptr)
{
    MemSource source;
    source.data = zip;
    mods::ExtractResult r = mods::extract_zip(source, sink, limits);
    if (source_out) *source_out = source;
    return r;
}

void test_valid()
{
    ZipBuilder b;
    b.add("rules.ini", "[General]\n");
    std::string big(200000, 'x');
    b.add("art/big.shp", big, deflated());
    b.add("maps/empty/", "");
    MemSink sink;
    MemSource source;
    mods::ExtractResult r = run(b.finish(), sink, mods::ArchiveLimits(), &source);
    CHECK(r.ok);
    CHECK(sink.files.size() == 2);
    CHECK(sink.files["rules.ini"] == "[General]\n");
    CHECK(sink.files["art/big.shp"].size() == big.size());
    CHECK(sink.dirs.count("maps/empty") == 1);
    CHECK(r.files == 2 && r.bytes == 10 + big.size());
    CHECK(sink.progress_done == sink.progress_total && sink.progress_total == r.bytes);
    // Streaming: no single read or write is the whole entry.
    CHECK(source.max_read <= 64 * 1024);
    CHECK(sink.max_write <= 64 * 1024);
}

void test_top_folder()
{
    ZipBuilder b;
    b.add("MyMod/rules.ini", "a");
    b.add("MyMod/art/x.shp", "bb");
    MemSink sink;
    CHECK(run(b.finish(), sink).ok);
    CHECK(sink.files.count("rules.ini") == 1);
    CHECK(sink.files.count("art/x.shp") == 1);

    // Two top folders: kept as they are.
    ZipBuilder c;
    c.add("one/a.txt", "a");
    c.add("two/b.txt", "b");
    MemSink sink2;
    CHECK(run(c.finish(), sink2).ok);
    CHECK(sink2.files.count("one/a.txt") == 1 && sink2.files.count("two/b.txt") == 1);

    // A single loose file keeps its name.
    ZipBuilder d;
    d.add("readme.txt", "hi");
    MemSink sink3;
    CHECK(run(d.finish(), sink3).ok);
    CHECK(sink3.files.count("readme.txt") == 1);
}

void test_bad_paths()
{
    std::vector<std::string> names = {"../evil.txt", "/abs.txt", "C:/drive.txt", "a/../../b.txt",
                                     std::string("a\0b", 3), std::string(600, 'a')};
    for (std::string const &name : names) {
        ZipBuilder b;
        b.add(name, "x");
        MemSink sink;
        mods::ExtractResult r = run(b.finish(), sink);
        CHECK(!r.ok);
        CHECK(sink.files.empty());
    }
    // A backslash path is normalized, not trusted.
    ZipBuilder b;
    b.add("art\\x.shp", "x");
    b.add("readme.txt", "y");
    MemSink sink;
    CHECK(run(b.finish(), sink).ok);
    CHECK(sink.files.count("art/x.shp") == 1);
}

void test_collisions()
{
    ZipBuilder b;
    b.add("Rules.INI", "a");
    b.add("rules.ini", "b");
    MemSink sink;
    mods::ExtractResult r = run(b.finish(), sink);
    CHECK(!r.ok);
    CHECK(r.why.find("share the path") != std::string::npos);

    ZipBuilder c;
    c.add("a", "file");
    c.add("a/b.txt", "under a file");
    MemSink sink2;
    CHECK(!run(c.finish(), sink2).ok);

    ZipBuilder d;
    d.add("dir/", "");
    d.add("dir", "a file with the folder's name");
    MemSink sink3;
    CHECK(!run(d.finish(), sink3).ok);
}

void test_links_and_specials()
{
    ZipBuilder b;
    b.add("link", "/etc/passwd", special(0120777u));
    MemSink sink;
    mods::ExtractResult r = run(b.finish(), sink);
    CHECK(!r.ok);
    CHECK(r.why.find("link") != std::string::npos);
    CHECK(sink.files.empty());

    ZipBuilder c;
    c.add("fifo", "", special(0010644u));
    MemSink sink2;
    CHECK(!run(c.finish(), sink2).ok);
}

void test_crc_and_sizes()
{
    ZipBuilder b;
    b.add("bad.txt", "hello", badCrc());
    MemSink sink;
    mods::ExtractResult r = run(b.finish(), sink);
    CHECK(!r.ok);
    CHECK(r.why.find("checksum") != std::string::npos);
    CHECK(sink.files.empty());
    CHECK(sink.aborted == 1);

    // A deflated entry that expands past its declared size stops early.
    ZipBuilder c;
    c.add("bomb.bin", std::string(100000, '\0'), deflatedDeclared(10));
    MemSink sink2;
    mods::ExtractResult r2 = run(c.finish(), sink2);
    CHECK(!r2.ok);
    CHECK(r2.why.find("larger than declared") != std::string::npos);

    // A declared size larger than the data.
    ZipBuilder d;
    d.add("short.txt", "abc", deflatedDeclared(10));
    MemSink sink3;
    mods::ExtractResult r3 = run(d.finish(), sink3);
    CHECK(!r3.ok);
    CHECK(r3.why.find("shorter than declared") != std::string::npos);
}

void test_unsupported()
{
    ZipBuilder b;
    b.add("x.txt", "x", flagged(1));   // encrypted
    MemSink sink;
    CHECK(!run(b.finish(), sink).ok);

    ZipBuilder c;
    c.add("x.txt", deflate_raw("x"), method(12));   // bzip2
    MemSink sink2;
    CHECK(!run(c.finish(), sink2).ok);

    ZipBuilder d;
    d.add("x.txt", "x");
    std::string zip = d.finish();
    zip[zip.size() - 12] = (char)0xFF;   // EOCD's entry count: the ZIP64 marker
    zip[zip.size() - 11] = (char)0xFF;
    MemSink sink3;
    CHECK(!run(zip, sink3).ok);

    // Truncated: no directory record any more.
    MemSink sink4;
    CHECK(!run(d.finish().substr(0, d.finish().size() - 10), sink4).ok);

    // Empty.
    ZipBuilder empty;
    MemSink sink5;
    CHECK(!run(empty.finish(), sink5).ok);
}

void test_local_name_mismatch()
{
    ZipBuilder b;
    b.add("good.txt", "x", localName("other.txt"));
    MemSink sink;
    mods::ExtractResult r = run(b.finish(), sink);
    CHECK(!r.ok);
    CHECK(r.why.find("differs") != std::string::npos);
}

void test_budget()
{
    ZipBuilder b;
    b.add("a.txt", "aaaa");
    b.add("b.txt", "bbbb");
    mods::ArchiveLimits limits;
    limits.max_entries = 1;
    MemSink sink;
    mods::ExtractResult r = run(b.finish(), sink, limits);
    CHECK(!r.ok);
    CHECK(r.why.find("too many entries") != std::string::npos);
    CHECK(sink.files.empty());

    ZipBuilder c;
    c.add("big.txt", std::string(1000, 'x'));
    mods::ArchiveLimits small;
    small.max_entry = 100;
    MemSink sink2;
    CHECK(!run(c.finish(), sink2, small).ok);

    // The free-space reserve stops the import before anything is written.
    ZipBuilder d;
    d.add("x.txt", "x");
    MemSink sink3;
    sink3.free = 100;
    CHECK(!run(d.finish(), sink3).ok);
    CHECK(sink3.files.empty());
}

void test_cancel()
{
    ZipBuilder b;
    b.add("a.bin", std::string(300000, 'a'), deflated());
    b.add("b.bin", std::string(300000, 'b'), deflated());
    MemSink sink;
    sink.cancel = true;
    mods::ExtractResult r = run(b.finish(), sink);
    CHECK(!r.ok);
    CHECK(r.cancelled);
    CHECK(r.why == "cancelled");
    CHECK(sink.files.empty());
}

}  // namespace

int main()
{
    test_valid();
    test_top_folder();
    test_bad_paths();
    test_collisions();
    test_links_and_specials();
    test_crc_and_sizes();
    test_unsupported();
    test_local_name_mismatch();
    test_budget();
    test_cancel();
    if (failures) {
        std::fprintf(stderr, "mod extract: %d check(s) failed\n", failures);
        return 1;
    }
    std::printf("mod extract: all checks passed\n");
    return 0;
}
