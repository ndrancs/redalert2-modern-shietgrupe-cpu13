// SPDX-License-Identifier: GPL-3.0-or-later
// Mods in the app (lane C16, mod support level 3): a .zip or .rar put in a Mods folder (on iOS the
// app's Documents/Mods, which the Files app shows) is unpacked into a folder of its name at the app's
// start (a .rar, RAR4 or RAR5, through libarchive: vendor/libarchive, on the Mac, iOS, Linux and Windows),
// and a mod's optional mod.ini names and describes it for the Enhancements page's Mod row.
// Native app code, not game code.
//
// mod.ini (optional, in the mod's folder, any case):
//   [Mod]
//   Name=Shown on the Mod row (else the folder's name)
//   Description=Shown under the page when the row is chosen
//   SkipStartup=yes   no logo, install intro or "Loading..." screen, as a mod's launcher starts the game
//   [Renames]         <pattern>=<replacement>: a file the game asks for read by another name ('#' a digit)
//   RULESMD.INI=RULESXX.INI
//   [Sources]         <file>=<archive>: a file inside a MIX taken from that archive first
//   [Game Modes]      a mod's game modes (port/src/mod_game_mode.cpp)
#include "mod_import.hpp"
#include "ra2port/mod_resources.hpp"

#include <ctype.h>
#include <dirent.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <string>
#include <vector>
#ifndef _WIN32
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#endif
// Where a Mods folder's archives are unpacked: everywhere the host runs. zlib is the system's on the Mac,
// iOS and Linux (lane L7), vendor/zlib on Windows (CMakeLists.txt ra2_zlib_sources).
#if defined(__APPLE__) || defined(__linux__) || defined(_WIN32)
#define RA2_MOD_ARCHIVES 1
#include <zlib.h>
#endif
#ifdef RA2_HAVE_LIBARCHIVE
#include <archive.h>
#include <archive_entry.h>
#include <locale.h>
#ifdef __APPLE__
#include <xlocale.h>   // newlocale and uselocale (glibc has them in locale.h)
#endif
#endif
#ifdef _WIN32
#include <wchar.h>
// Keep windows.h out of this translation unit (its global Win32 aliases clash
// with the port's own declarations). These three Kernel32 APIs are enough to
// unlink a staging-tree reparse point without enumerating its target.
extern "C" __declspec(dllimport) unsigned long __stdcall GetFileAttributesW(const wchar_t *);
extern "C" __declspec(dllimport) int __stdcall DeleteFileW(const wchar_t *);
extern "C" __declspec(dllimport) int __stdcall RemoveDirectoryW(const wchar_t *);
#endif

namespace {
// The file system by UTF-8 names. On Windows the C runtime's narrow calls read a name in the system's code
// page, where a mod's or an archive entry's non-ASCII name (RAR4's Unicode names, say) is lost: there each
// goes through the runtime's UTF-16 calls instead. (No <windows.h> here: the port's own Win32 names clash.)
#ifdef _WIN32
std::wstring wide(const std::string &s)
{
    std::wstring w;
    for (size_t i = 0; i < s.size();) {
        unsigned char c = (unsigned char)s[i];
        uint32_t cp = c;
        int more = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
        if (more) cp = c & (0x3F >> more);
        ++i;
        for (int k = 0; k < more && i < s.size(); ++k, ++i) cp = cp << 6 | ((unsigned char)s[i] & 0x3F);
        if (cp >= 0x10000) {
            cp -= 0x10000;
            w += (wchar_t)(0xD800 + (cp >> 10));
            w += (wchar_t)(0xDC00 + (cp & 0x3FF));
        } else {
            w += (wchar_t)cp;
        }
    }
    return w;
}
std::string utf8(const wchar_t *w)
{
    std::string s;
    for (; *w; ++w) {
        uint32_t cp = (uint16_t)*w;
        if (cp >= 0xD800 && cp < 0xDC00 && w[1] >= 0xDC00 && w[1] < 0xE000) cp = 0x10000 + ((cp - 0xD800) << 10) + ((uint16_t)*++w - 0xDC00);
        if (cp < 0x80) s += (char)cp;
        else if (cp < 0x800) { s += (char)(0xC0 | cp >> 6); s += (char)(0x80 | (cp & 0x3F)); }
        else if (cp < 0x10000) { s += (char)(0xE0 | cp >> 12); s += (char)(0x80 | (cp >> 6 & 0x3F)); s += (char)(0x80 | (cp & 0x3F)); }
        else { s += (char)(0xF0 | cp >> 18); s += (char)(0x80 | (cp >> 12 & 0x3F)); s += (char)(0x80 | (cp >> 6 & 0x3F)); s += (char)(0x80 | (cp & 0x3F)); }
    }
    return s;
}
FILE *open_file(const std::string &p, const char *mode) { return _wfopen(wide(p).c_str(), wide(mode).c_str()); }
bool is_dir(const std::string &p)
{
    struct _stat64 st;
    return _wstat64(wide(p).c_str(), &st) == 0 && (st.st_mode & _S_IFMT) == _S_IFDIR;
}
bool new_dir(const std::string &p) { return _wmkdir(wide(p).c_str()) == 0; }
bool move_to(const std::string &from, const std::string &to) { return _wrename(wide(from).c_str(), wide(to).c_str()) == 0; }
// A folder's names (without "." and ".."); empty when it cannot be read.
std::vector<std::string> list_dir(const std::string &p)
{
    std::vector<std::string> names;
    if (_WDIR *d = _wopendir(wide(p).c_str())) {
        while (struct _wdirent *e = _wreaddir(d))
            if (wcscmp(e->d_name, L".") && wcscmp(e->d_name, L"..")) names.push_back(utf8(e->d_name));
        _wclosedir(d);
    }
    return names;
}
#else
FILE *open_file(const std::string &p, const char *mode) { return fopen(p.c_str(), mode); }
bool is_dir(const std::string &p)
{
    struct stat st;
    return stat(p.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}
bool new_dir(const std::string &p) { return mkdir(p.c_str(), 0755) == 0; }
bool move_to(const std::string &from, const std::string &to) { return rename(from.c_str(), to.c_str()) == 0; }
std::vector<std::string> list_dir(const std::string &p)
{
    std::vector<std::string> names;
    if (DIR *d = opendir(p.c_str())) {
        while (struct dirent *e = readdir(d))
            if (strcmp(e->d_name, ".") && strcmp(e->d_name, "..")) names.push_back(e->d_name);
        closedir(d);
    }
    return names;
}
#endif
bool make_dirs(const std::string &path)
{
    std::string at;
    for (size_t i = 0; i <= path.size(); ++i) {
        if (i == path.size() || path[i] == '/') {
            if (!at.empty() && !is_dir(at) && !new_dir(at)) return false;
        }
        if (i < path.size()) at += path[i];
    }
    return true;
}
std::string trim(std::string s)
{
    size_t a = 0, b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r' || s[a] == '\n')) ++a;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r' || s[b - 1] == '\n')) --b;
    return s.substr(a, b - a);
}
uint32_t rd32(const unsigned char *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
uint16_t rd16(const unsigned char *p) { return (uint16_t)(p[0] | p[1] << 8); }

// A path inside the archive that stays inside the folder: no absolute path, no "..", no drive.
bool safe_name(const std::string &name)
{
    if (name.empty() || name[0] == '/' || name[0] == '\\' || name.find(':') != std::string::npos) return false;
    size_t start = 0;
    while (start <= name.size()) {
        size_t end = name.find_first_of("/\\", start);
        if (end == std::string::npos) end = name.size();
        if (name.compare(start, end - start, "..") == 0 && end - start == 2) return false;
        start = end + 1;
    }
    return true;
}

#ifdef RA2_MOD_ARCHIVES
// Unpacks a .zip (stored and deflated entries; no ZIP64, no encryption) into folder. When every entry
// sits in one top folder, that folder's contents go to folder (a zipped mod folder). False on an
// archive it cannot read; nothing half written is left as the mod (the caller unpacks into a temporary
// folder and renames it).
bool unzip(const std::string &zip, const std::string &folder)
{
    FILE *f = open_file(zip, "rb");
    if (!f) return false;
    std::vector<unsigned char> data;
    unsigned char buf[65536];
    size_t n;
    while ((n = fread(buf, 1, sizeof buf, f)) > 0) data.insert(data.end(), buf, buf + n);
    fclose(f);
    if (data.size() < 22) return false;
    size_t eocd = std::string::npos;
    for (size_t i = data.size() - 22 + 1; i-- > 0 && data.size() - i <= 22 + 65535;) {
        if (rd32(&data[i]) == 0x06054b50) { eocd = i; break; }
    }
    if (eocd == std::string::npos) return false;
    uint32_t entries = rd16(&data[eocd + 10]), dir_size = rd32(&data[eocd + 12]), dir_at = rd32(&data[eocd + 16]);
    if ((uint64_t)dir_at + dir_size > data.size()) return false;
    struct Entry { std::string name; uint32_t method, comp, size, local; bool link; };
    std::vector<Entry> list;
    size_t p = dir_at;
    for (uint32_t i = 0; i < entries; ++i) {
        if (p + 46 > data.size() || rd32(&data[p]) != 0x02014b50) return false;
        uint16_t flags = rd16(&data[p + 8]);
        Entry e;
        e.method = rd16(&data[p + 10]);
        e.comp = rd32(&data[p + 20]);
        e.size = rd32(&data[p + 24]);
        uint16_t name_len = rd16(&data[p + 28]), extra = rd16(&data[p + 30]), comment = rd16(&data[p + 32]);
        e.local = rd32(&data[p + 42]);
        // A symbolic link (a Unix zip: made by host 3, S_IFLNK in the external attributes' top half): skipped.
        e.link = data[p + 5] == 3 && ((rd32(&data[p + 38]) >> 16) & 0170000) == 0120000;
        if (p + 46 + name_len > data.size()) return false;
        e.name.assign((const char *)&data[p + 46], name_len);
        p += 46 + name_len + extra + comment;
        if (flags & 1) return false;                                           // encrypted
        if (e.comp == 0xFFFFFFFFu || e.size == 0xFFFFFFFFu || e.local == 0xFFFFFFFFu) return false;   // ZIP64
        for (char &c : e.name) if (c == '\\') c = '/';
        if (e.name.compare(0, 9, "__MACOSX/") == 0) continue;               // Finder's resource forks
        if (!safe_name(e.name)) return false;
        list.push_back(e);
    }
    // One top folder holding everything: strip it.
    std::string top;
    bool one_top = !list.empty();
    for (const Entry &e : list) {
        size_t slash = e.name.find('/');
        std::string first = slash == std::string::npos ? std::string() : e.name.substr(0, slash + 1);
        if (first.empty() || (!top.empty() && first != top)) { one_top = false; break; }
        top = first;
    }
    if (!make_dirs(folder)) return false;
    for (const Entry &e : list) {
        std::string name = one_top ? e.name.substr(top.size()) : e.name;
        if (name.empty() || e.link) continue;
        std::string out = folder + "/" + name;
        if (name.back() == '/') {
            if (!make_dirs(out.substr(0, out.size() - 1))) return false;
            continue;
        }
        size_t slash = out.find_last_of('/');
        if (!make_dirs(out.substr(0, slash))) return false;
        if ((uint64_t)e.local + 30 > data.size() || rd32(&data[e.local]) != 0x04034b50) return false;
        size_t at = e.local + 30 + rd16(&data[e.local + 26]) + rd16(&data[e.local + 28]);
        if ((uint64_t)at + e.comp > data.size()) return false;
        std::vector<unsigned char> bytes(e.size);
        if (e.method == 0) {
            if (e.comp != e.size) return false;
            if (e.size) memcpy(bytes.data(), &data[at], e.size);
        } else if (e.method == 8) {
            z_stream z = {};
            if (inflateInit2(&z, -15) != Z_OK) return false;
            z.next_in = &data[at];
            z.avail_in = e.comp;
            z.next_out = bytes.data();
            z.avail_out = e.size;
            int r = inflate(&z, Z_FINISH);
            inflateEnd(&z);
            if (r != Z_STREAM_END || z.total_out != e.size) return false;
        } else {
            return false;                                                      // another method
        }
        FILE *o = open_file(out, "wb");
        if (!o) return false;
        bool ok = fwrite(bytes.data(), 1, bytes.size(), o) == bytes.size();
        fclose(o);
        if (!ok) return false;
    }
    return true;
}
#endif

#ifndef _WIN32
// Remove entries relative to pinned directory descriptors. `stat` plus a
// string-based recursive walk follows symlinks, and even an lstat-only check
// leaves a swap window before opendir. O_NOFOLLOW/openat/unlinkat keep every
// recursion inside the directory entry that was inspected.
bool remove_entry_at(int parent, const char *name)
{
    struct stat st;
    if (fstatat(parent, name, &st, AT_SYMLINK_NOFOLLOW) != 0) return errno == ENOENT;
    if (!S_ISDIR(st.st_mode)) return unlinkat(parent, name, 0) == 0;

    int child = openat(parent, name, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
    if (child < 0) return false;
    DIR *dir = fdopendir(dup(child));
    if (!dir) { close(child); return false; }
    bool ok = true;
    while (struct dirent *entry = readdir(dir)) {
        if (!strcmp(entry->d_name, ".") || !strcmp(entry->d_name, "..")) continue;
        if (!remove_entry_at(child, entry->d_name)) ok = false;
    }
    closedir(dir);
    close(child);
    if (!ok) return false;
    return unlinkat(parent, name, AT_REMOVEDIR) == 0 || errno == ENOENT;
}
#endif

void remove_tree(const std::string &path)
{
#ifndef _WIN32
    size_t slash = path.find_last_of('/');
    std::string parent_path = slash == std::string::npos ? "." : slash == 0 ? "/" : path.substr(0, slash);
    std::string name = slash == std::string::npos ? path : path.substr(slash + 1);
    if (name.empty() || name == "." || name == "..") return;
    int parent = open(parent_path.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (parent < 0) return;
    (void)remove_entry_at(parent, name.c_str());
    close(parent);
#else
    constexpr unsigned long invalid_attributes = 0xFFFFFFFFUL;
    constexpr unsigned long directory_attribute = 0x10UL;
    constexpr unsigned long reparse_attribute = 0x400UL;
    std::wstring wpath = wide(path);
    unsigned long attributes = GetFileAttributesW(wpath.c_str());
    if (attributes == invalid_attributes) return;
    if (attributes & reparse_attribute) {
        // Junctions and directory symlinks must be unlinked as entries. Never
        // descend through them, even when the target is outside the mod root.
        if (attributes & directory_attribute) (void)RemoveDirectoryW(wpath.c_str());
        else (void)DeleteFileW(wpath.c_str());
        return;
    }
    if (!(attributes & directory_attribute)) {
        (void)DeleteFileW(wpath.c_str());
        return;
    }
    for (const std::string &name : list_dir(path)) remove_tree(path + "/" + name);
    (void)RemoveDirectoryW(wpath.c_str());
#endif
}

#ifdef RA2_HAVE_LIBARCHIVE
// Unpacks a .rar (RAR4, RAR5; or a zip our reader cannot read) with libarchive, by unzip's rules: names
// that stay inside folder, Finder's __MACOSX/ left out, one top folder stripped, plain files and folders
// only (symbolic and hard links skipped). Two passes: the names first (for the top folder), then the data.
// A header's ARCHIVE_WARN (a name not convertible, say) still gives an entry; an unusable name refuses the archive.
bool unpack_libarchive_here(const std::string &path, const std::string &folder)
{
    auto open = [&]() -> struct archive * {
        struct archive *a = archive_read_new();
        archive_read_support_format_rar(a);
        archive_read_support_format_rar5(a);
        archive_read_support_format_zip(a);
#ifdef _WIN32
        // A RAR4 name without the Unicode flag in UTF-8 (what Unix tools write), as the Mac and Linux read it under
        // their UTF-8 locale, not in the system's code page (libarchive's choice on Windows; WinRAR flags any
        // non-ASCII name Unicode, and RAR5's names are always UTF-8).
        archive_read_set_format_option(a, "rar", "hdrcharset", "UTF-8");
        int opened = archive_read_open_filename_w(a, wide(path).c_str(), 65536);   // the name in UTF-16, as above
#else
        int opened = archive_read_open_filename(a, path.c_str(), 65536);
#endif
        if (opened != ARCHIVE_OK) { archive_read_free(a); return nullptr; }
        return a;
    };
    auto entry_name = [](struct archive_entry *e) {
        const char *n = archive_entry_pathname_utf8(e);
        if (!n) n = archive_entry_pathname(e);
        std::string name = n ? n : "";
        for (char &c : name) if (c == '\\') c = '/';
        // A RAR keeps a folder's name without the zip's '/': add it, so a mod folder's own entry
        // counts as that top folder.
        if (archive_entry_filetype(e) == AE_IFDIR && !name.empty() && name.back() != '/') name += '/';
        return name;
    };
    struct archive *a = open();
    if (!a) return false;
    std::vector<std::string> names;
    struct archive_entry *e;
    int r;
    while ((r = archive_read_next_header(a, &e)) == ARCHIVE_OK || r == ARCHIVE_WARN) {
        std::string name = entry_name(e);
        if (name.compare(0, 9, "__MACOSX/") == 0) continue;
        if (!safe_name(name)) { archive_read_free(a); return false; }
        names.push_back(name);
    }
    archive_read_free(a);
    if (r != ARCHIVE_EOF || names.empty()) return false;
    std::string top;
    bool one_top = true;
    for (const std::string &n : names) {
        size_t slash = n.find('/');
        std::string first = slash == std::string::npos ? std::string() : n.substr(0, slash + 1);
        if (first.empty() || (!top.empty() && first != top)) { one_top = false; break; }
        top = first;
    }
    if (!make_dirs(folder) || !(a = open())) return false;
    bool ok = true;
    while (ok && ((r = archive_read_next_header(a, &e)) == ARCHIVE_OK || r == ARCHIVE_WARN)) {
        std::string name = entry_name(e);
        if (name.compare(0, 9, "__MACOSX/") == 0 || !safe_name(name)) continue;
        if (one_top) name = name.substr(top.size());
        while (!name.empty() && name.back() == '/') name.pop_back();
        if (name.empty()) continue;
        std::string out = folder + "/" + name;
        mode_t type = archive_entry_filetype(e);
        if (type == AE_IFDIR) { ok = make_dirs(out); continue; }
        if (type != AE_IFREG || archive_entry_hardlink(e)) continue;        // links and devices: not a mod's
        if (!make_dirs(out.substr(0, out.find_last_of('/')))) { ok = false; break; }
        FILE *o = open_file(out, "wb");
        if (!o) { ok = false; break; }
        const void *block;
        size_t size;
        la_int64_t offset;
        while ((r = archive_read_data_block(a, &block, &size, &offset)) == ARCHIVE_OK) {
#ifdef _WIN32
            if (_fseeki64(o, offset, SEEK_SET) != 0 || fwrite(block, 1, size, o) != size) { ok = false; break; }
#else
            if (fseeko(o, offset, SEEK_SET) != 0 || fwrite(block, 1, size, o) != size) { ok = false; break; }
#endif
        }
        if (r != ARCHIVE_EOF) ok = false;
        if (fclose(o) != 0) ok = false;
    }
    if (ok && r != ARCHIVE_EOF) ok = false;
    if (!ok) fprintf(stderr, "mods: %s: %s\n", path.c_str(), archive_error_string(a) ? archive_error_string(a) : "unreadable");
    archive_read_free(a);
    return ok;
}

// RAR4 keeps Unicode names as UTF-16, which libarchive turns into the locale's character set: the app's is "C"
// (ASCII), where such a name is lost. A UTF-8 locale for this thread, while unpacking, keeps them whole. (Windows:
// libarchive keeps the UTF-16 name and archive_entry_pathname_utf8 converts it itself; no locale is needed.)
#ifdef _WIN32
bool unpack_libarchive(const std::string &path, const std::string &folder) { return unpack_libarchive_here(path, folder); }
#else
bool unpack_libarchive(const std::string &path, const std::string &folder)
{
    locale_t utf8 = newlocale(LC_CTYPE_MASK, "UTF-8", (locale_t)0);
    if (!utf8) utf8 = newlocale(LC_CTYPE_MASK, "C.UTF-8", (locale_t)0);   // glibc's name (it has no bare "UTF-8")
    locale_t was = utf8 ? uselocale(utf8) : (locale_t)0;
    bool ok = unpack_libarchive_here(path, folder);
    if (utf8) {
        uselocale(was);
        freelocale(utf8);
    }
    return ok;
}
#endif
#endif

#ifdef RA2_MOD_ARCHIVES
// Unpacks a mod's archive into folder: our own reader for a .zip, libarchive (where built) for a .rar and
// for a .zip our reader cannot read (ZIP64, another method).
bool unpack(const std::string &path, const std::string &folder)
{
    size_t len = path.size();
    if (len > 4 && !strcasecmp(path.c_str() + len - 4, ".zip") && unzip(path, folder)) return true;
#ifdef RA2_HAVE_LIBARCHIVE
    remove_tree(folder);
    return unpack_libarchive(path, folder);
#else
    return false;
#endif
}

// A mod archive's name: <name>.zip, or <name>.rar where libarchive is built.
bool archive_name(const char *name)
{
    size_t len = strlen(name);
    if (name[0] == '.' || len < 5) return false;
    const char *ext = name + len - 4;
    if (!strcasecmp(ext, ".zip")) return true;
#ifdef RA2_HAVE_LIBARCHIVE
    if (!strcasecmp(ext, ".rar")) return true;
#endif
    return false;
}
#endif
}  // namespace

namespace mods {

int import_zips(const std::string &mods_dir)
{
    int imported = 0;
#ifdef RA2_MOD_ARCHIVES
    std::vector<std::string> zips;
    for (const std::string &name : list_dir(mods_dir))
        if (archive_name(name.c_str())) zips.push_back(name);
    for (const std::string &zip : zips) {
        std::string name = zip.substr(0, zip.size() - 4);
        std::string folder = mods_dir + "/" + name;
        if (is_dir(folder)) continue;                                          // already unpacked
        std::string temp = mods_dir + "/.importing-" + name;
        remove_tree(temp);
        if (unpack(mods_dir + "/" + zip, temp) && move_to(temp, folder)) {
            fprintf(stderr, "mods: %s unpacked into Mods/%s\n", zip.c_str(), name.c_str());
            ++imported;
        } else {
            remove_tree(temp);
            fprintf(stderr, "mods: %s could not be unpacked (a .zip of stored or deflated files, or a .rar, is needed)\n", zip.c_str());
        }
    }
#else
    (void)mods_dir;
#endif
    return imported;
}

#ifndef _WIN32
namespace {
bool map_file(const char *name)
{
    const char *dot = strrchr(name, '.');
    return dot && (!strcasecmp(dot, ".mmx") || !strcasecmp(dot, ".yro") || !strcasecmp(dot, ".mpr") ||
                   !strcasecmp(dot, ".yrm") || !strcasecmp(dot, ".map"));
}
// Moves the map files below dir (any depth) up to top; the first of a name wins.
int lift_maps(const std::string &dir, const std::string &top, int depth)
{
    int moved = 0;
    if (depth > 4) return 0;
    std::vector<std::string> subs;
    if (DIR *d = opendir(dir.c_str())) {
        while (struct dirent *e = readdir(d)) {
            if (e->d_name[0] == '.') continue;
            std::string p = dir + "/" + e->d_name;
            struct stat st;
            if (lstat(p.c_str(), &st) != 0) continue;
            if (S_ISDIR(st.st_mode)) { subs.push_back(p); continue; }
            if (!S_ISREG(st.st_mode)) continue;
            if (dir == top || !map_file(e->d_name)) continue;
            std::string to = top + "/" + e->d_name;
            if (lstat(to.c_str(), &st) == 0) continue;
            if (rename(p.c_str(), to.c_str()) == 0) ++moved;
        }
        closedir(d);
    }
    for (const std::string &sub : subs) moved += lift_maps(sub, top, depth + 1);
    return moved;
}
}  // namespace
#endif

int gather_map_pack(const std::string &pack_dir)
{
    int moved = 0;
#ifndef _WIN32
    // A .zip or .rar (archive_name), or a self-extracting .exe that is a zip (read, never run), inside the pack.
    std::vector<std::string> archives;
    if (DIR *d = opendir(pack_dir.c_str())) {
        while (struct dirent *e = readdir(d)) {
            size_t len = strlen(e->d_name);
            if (e->d_name[0] == '.' || len < 5) continue;
            struct stat st;
            if (lstat((pack_dir + "/" + e->d_name).c_str(), &st) != 0 || !S_ISREG(st.st_mode)) continue;
            if (archive_name(e->d_name) || !strcasecmp(e->d_name + len - 4, ".exe")) archives.push_back(e->d_name);
        }
        closedir(d);
    }
    for (const std::string &a : archives) {
        std::string marker = pack_dir + "/.unpacked-" + a;
        struct stat st;
        if (lstat(marker.c_str(), &st) == 0 || errno != ENOENT) continue;
        std::string temp = pack_dir + "/.archive-" + a;
        remove_tree(temp);
        bool exe = !strcasecmp(a.c_str() + a.size() - 4, ".exe");
        bool ok = exe ? unzip(pack_dir + "/" + a, temp) : unpack(pack_dir + "/" + a, temp);
        int n = ok ? lift_maps(temp, pack_dir, 0) : 0;
        // Maps straight at the archive's top (lift_maps moves only those below a top): moved here too.
        if (ok) {
            if (DIR *d = opendir(temp.c_str())) {
                while (struct dirent *e = readdir(d)) {
                    if (e->d_name[0] == '.' || !map_file(e->d_name)) continue;
                    std::string to = pack_dir + "/" + e->d_name;
                    if (lstat(to.c_str(), &st) == 0) continue;
                    if (rename((temp + "/" + e->d_name).c_str(), to.c_str()) == 0) ++n;
                }
                closedir(d);
            }
        }
        remove_tree(temp);
        fprintf(stderr, "map pack: %s: %s (%d map files)\n", a.c_str(), ok ? "unpacked" : "not an archive read here", n);
        if (ok) {
            int marker_fd = open(marker.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0600);
            if (marker_fd >= 0) close(marker_fd);
        }
        moved += n;
    }
    moved += lift_maps(pack_dir, pack_dir, 0);
#else
    (void)pack_dir;
#endif
    return moved;
}

namespace {
// A mod.ini section's <name>=<value> lines (any case for the file and section names). file_names: both sides are
// file names in the mod's folder: neither empty, and none with a slash or backslash, "..", or a drive's ':' (a
// name that could reach outside the folder is refused, logged).
std::vector<std::pair<std::string, std::string>> ini_pairs(const std::string &mod_dir, const char *section, bool file_names)
{
    std::vector<std::pair<std::string, std::string>> out;
    std::string ini;
    if (DIR *d = opendir(mod_dir.c_str())) {
        while (struct dirent *e = readdir(d))
            if (!strcasecmp(e->d_name, "mod.ini")) ini = mod_dir + "/" + e->d_name;
        closedir(d);
    }
    FILE *f = ini.empty() ? nullptr : fopen(ini.c_str(), "r");
    if (!f) return out;
    char line[1024];
    bool in = false;
    while (fgets(line, sizeof line, f)) {
        std::string l = trim(line);
        if (l.size() >= 3 && (unsigned char)l[0] == 0xEF && (unsigned char)l[1] == 0xBB && (unsigned char)l[2] == 0xBF) l = trim(l.substr(3));
        if (l.empty() || l[0] == ';' || l[0] == '#') continue;
        if (l[0] == '[') { in = l.size() == strlen(section) + 2 && !strncasecmp(l.c_str() + 1, section, strlen(section)); continue; }
        size_t eq = l.find('=');
        if (!in || eq == std::string::npos) continue;
        std::string from = trim(l.substr(0, eq)), to = trim(l.substr(eq + 1));
        if (from.empty()) continue;
        if (file_names) {
            auto outside = [](const std::string &n) {
                return n.find_first_of("/\\:") != std::string::npos || n.find("..") != std::string::npos;
            };
            if (to.empty()) continue;
            if (outside(from) || outside(to)) {
                fprintf(stderr, "mod: [%s] %s=%s refused: a file name in the mod's folder has no '/', '\\', '..' or ':'\n",
                        section, from.c_str(), to.c_str());
                continue;
            }
        }
        out.push_back({from, to});
    }
    fclose(f);
    return out;
}
bool yes(std::string v)
{
    for (char &c : v) c = (char)tolower((unsigned char)c);
    return v == "yes" || v == "true" || v == "1";
}
}  // namespace

std::vector<std::pair<std::string, std::string>> renames(const std::string &mod_dir)
{
    std::vector<std::pair<std::string, std::string>> out = ini_pairs(mod_dir, "Renames", true);
    std::vector<std::string> files;
    if (DIR *d = opendir(mod_dir.c_str())) {
        while (struct dirent *e = readdir(d)) {
            std::string name = e->d_name;
            if (name.size() < 4 || strcasecmp(name.c_str() + name.size() - 4, ".mix") != 0) continue;
            struct stat st;
            std::string path = mod_dir + "/" + name;
            if (lstat(path.c_str(), &st) == 0 && S_ISREG(st.st_mode)) files.push_back(name);
        }
        closedir(d);
    }
    // Mods that ship their expansion archives under a different two-letter
    // family (for example, a numbered XX archive family) need the engine's
    // standard MD bootstrap names mapped onto those files. Explicit mod.ini
    // rows remain first and therefore keep precedence over inferred aliases.
    std::vector<ra2port::modres::Rename> inferred = ra2port::modres::discover_numbered_mix_renames(files);
    for (ra2port::modres::Rename const &rename : inferred) {
        bool explicit_name = false;
        for (std::pair<std::string, std::string> const &entry : out)
            if (!strcasecmp(entry.first.c_str(), rename.from.c_str())) { explicit_name = true; break; }
        if (!explicit_name) out.push_back({rename.from, rename.to});
    }
    return out;
}

std::vector<std::pair<std::string, std::string>> sources(const std::string &mod_dir)
{
    return ini_pairs(mod_dir, "Sources", true);
}

bool skips_startup(const std::string &mod_dir)
{
    for (const auto &kv : ini_pairs(mod_dir, "Mod", false))
        if (!strcasecmp(kv.first.c_str(), "SkipStartup")) return yes(kv.second);
    return false;
}

bool needs_ares(const std::string &mod_dir)
{
    if (DIR *d = opendir(mod_dir.c_str())) {
        bool files = false;
        while (struct dirent *e = readdir(d))
            if (!strcasecmp(e->d_name, "Ares.dll") || !strcasecmp(e->d_name, "Syringe.exe")) files = true;
        closedir(d);
        if (files) return true;
    }
    for (const auto &kv : ini_pairs(mod_dir, "Mod", false)) {
        std::string v = kv.second;
        for (char &c : v) c = (char)tolower((unsigned char)c);
        if (!strcasecmp(kv.first.c_str(), "Requires")) {
            size_t at = 0;
            while (at <= v.size()) {
                size_t end = v.find(',', at);
                if (end == std::string::npos) end = v.size();
                std::string requirement = trim(v.substr(at, end - at));
                if (requirement == "ares") return true;
                at = end + 1;
            }
        }
        if (!strcasecmp(kv.first.c_str(), "Ares") && yes(kv.second)) return true;
    }
    return false;
}

bool manifest(const std::string &mod_dir, std::string *name, std::string *description)
{
    std::string path;
    for (const std::string &name : list_dir(mod_dir))
        if (!strcasecmp(name.c_str(), "mod.ini")) { path = mod_dir + "/" + name; break; }
    FILE *f = path.empty() ? nullptr : open_file(path, "r");
    if (!f) return false;
    char line[1024];
    bool in_mod = false, found = false;
    while (fgets(line, sizeof line, f)) {
        std::string l = trim(line);
        if (l.size() >= 3 && (unsigned char)l[0] == 0xEF && (unsigned char)l[1] == 0xBB && (unsigned char)l[2] == 0xBF) l = trim(l.substr(3));
        if (l.empty() || l[0] == ';' || l[0] == '#') continue;
        if (l[0] == '[') { in_mod = !strcasecmp(l.c_str(), "[Mod]"); continue; }
        size_t eq = l.find('=');
        if (!in_mod || eq == std::string::npos) continue;
        std::string key = trim(l.substr(0, eq)), value = trim(l.substr(eq + 1));
        if (!strcasecmp(key.c_str(), "Name") && !value.empty()) { if (name) *name = value; found = true; }
        else if (!strcasecmp(key.c_str(), "Description") && !value.empty()) { if (description) *description = value; found = true; }
    }
    fclose(f);
    return found;
}

char game(const std::string &mod_dir)
{
    for (const auto &kv : ini_pairs(mod_dir, "Mod", false)) {
        if (strcasecmp(kv.first.c_str(), "Game") != 0) continue;
        std::string v = kv.second;
        for (char &ch : v) ch = (char)tolower((unsigned char)ch);
        if (v == "yr" || v == "yuri" || v == "yuri's revenge" || v == "ra2md" || v == "ra2yr") return 'y';
        if (v == "ra2" || v == "redalert2" || v == "red alert 2") return 'r';
    }
    bool yr = false, ra2 = false;
    if (DIR *d = opendir(mod_dir.c_str())) {
        while (struct dirent *e = readdir(d)) {
            std::string n = e->d_name;
            for (char &ch : n) ch = (char)tolower((unsigned char)ch);
            auto ends = [&](const char *x) { size_t k = strlen(x); return n.size() >= k && n.compare(n.size() - k, k, x) == 0; };
            if (n == "gamemd.exe" || n == "ares.dll" || n == "syringe.exe" || n.rfind("ra2md.", 0) == 0 ||
                ends("md.ini") || ends("md.mix") || n.rfind("expandmd", 0) == 0)
                yr = true;
            else if (n == "game.exe" || n == "ra2.mix" || n == "ra2.ini" || n == "rules.ini" || n == "art.ini" ||
                     n == "ai.ini" || (n.size() == 12 && n.rfind("expand", 0) == 0 && isdigit((unsigned char)n[6]) &&
                                       isdigit((unsigned char)n[7]) && ends(".mix")))   // expandNN.mix, not expandmo95.mix
                ra2 = true;
        }
        closedir(d);
    }
    // mod.ini: made for Ares (Yuri's Revenge only), or renaming Yuri's Revenge's own files (Mental Omega's
    // RULESMD.INI=RULESMO.INI; its folder has neither gamemd.exe nor, copied without its Windows files, Ares.dll).
    if (!yr && needs_ares(mod_dir)) yr = true;
    if (!yr)
        for (const auto &kv : ini_pairs(mod_dir, "Renames", false)) {
            std::string k = kv.first;
            for (char &ch : k) ch = (char)tolower((unsigned char)ch);
            if (k.find("md.") != std::string::npos || k.find("md##") != std::string::npos) { yr = true; break; }
        }
    return yr ? 'y' : ra2 ? 'r' : 0;
}

}  // namespace mods
