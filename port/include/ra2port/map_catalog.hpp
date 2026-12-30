// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <fstream>
#include <string>
#include <unordered_set>
#include <vector>
#include <sys/stat.h>

namespace ra2port {
struct CatalogMap {
    std::string file, description;
    int min, max;
};

// ModShellConfig writes a complete launch snapshot before it starts SDL.
// Never serve part of a malformed snapshot or a catalog for another mod.
inline bool read_map_catalog(const std::string &path, const char *root, std::vector<CatalogMap> &out)
{
    struct stat file_stat{}, expected{}, recorded{};
    if (path.empty() || stat(path.c_str(), &file_stat) || !S_ISREG(file_stat.st_mode) ||
        file_stat.st_size > 8 * 1024 * 1024) return false;
    std::ifstream in(path);
    std::string line;
    if (!std::getline(in, line) || line.compare(0, 8, "RA2MAP1\t")) return false;
    size_t tab = line.find('\t', 8);
    if (tab == std::string::npos || tab <= 8 || tab > 13 || line.find('\0') != std::string::npos) return false;
    size_t count = 0;
    for (size_t i = 8; i < tab; ++i) {
        if (line[i] < '0' || line[i] > '9') return false;
        count = count * 10 + (line[i] - '0');
    }
    if (!count || stat(root, &expected) || stat(line.c_str() + tab + 1, &recorded) ||
        expected.st_dev != recorded.st_dev || expected.st_ino != recorded.st_ino) return false;
    std::vector<CatalogMap> rows;
    std::unordered_set<std::string> seen;
    while (std::getline(in, line)) {
        if (in.eof() || rows.size() >= count || line.size() < 10 || line[1] != '\t' || line[3] != '\t' ||
            line[0] < '2' || line[2] > '8' || line[0] > line[2] || line.find('\0') != std::string::npos) return false;
        tab = line.find('\t', 4);
        if (tab == std::string::npos || tab <= 8 || tab >= 264) return false;
        std::string file = line.substr(4, tab - 4), key = file;
        if (file[0] == '/' || file.find("..") != std::string::npos ||
            file.find_first_of("\\:\r") != std::string::npos) return false;
        for (char &c : key) if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
        std::string ext = key.substr(key.size() - 4);
        if ((ext != ".map" && ext != ".yrm" && ext != ".mpr") || !seen.insert(key).second) return false;
        for (char &c : file) if (c == '/') c = '\\';
        rows.push_back({file, line.substr(tab + 1), line[0] - '0', line[2] - '0'});
    }
    if (!in.eof() || rows.size() != count) return false;
    out.swap(rows);
    return true;
}
} // namespace ra2port
