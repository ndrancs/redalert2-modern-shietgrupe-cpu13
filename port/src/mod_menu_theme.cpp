// SPDX-License-Identifier: GPL-3.0-or-later
// Runtime resolver for generic CnCNet/DTA mod main-menu backgrounds.
#include "ra2port/mod_menu_theme.hpp"
#include "ra2port/win32_port.hpp"

#include <dirent.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

#include <string>
#include <vector>

namespace {

std::string find_child_icase(const std::string &dir, const std::string &name)
{
    DIR *dp = opendir(dir.c_str());
    if (!dp) return "";
    std::string result;
    while (struct dirent *ent = readdir(dp)) {
        if (!ent->d_name[0] || strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0) continue;
        if (strcasecmp(ent->d_name, name.c_str()) == 0) {
            result = dir + "/" + ent->d_name;
            break;
        }
    }
    closedir(dp);
    return result;
}

std::string find_path_icase(const std::string &root, const std::string &rel)
{
    std::string cur = root;
    size_t pos = 0;
    std::string norm = ra2port::mod_menu::normalize_rel_slashes(rel);
    while (pos <= norm.size()) {
        size_t slash = norm.find('/', pos);
        std::string part = (slash == std::string::npos) ? norm.substr(pos) : norm.substr(pos, slash - pos);
        if (!part.empty()) {
            cur = find_child_icase(cur, part);
            if (cur.empty()) return "";
        }
        if (slash == std::string::npos) break;
        pos = slash + 1;
    }
    struct stat st;
    if (stat(cur.c_str(), &st) != 0 || !S_ISREG(st.st_mode)) return "";
    return cur;
}

std::string read_small_text_file(const std::string &path)
{
    if (path.empty()) return "";
    FILE *f = fopen(path.c_str(), "rb");
    if (!f) return "";
    std::string out;
    char buf[4096];
    size_t total = 0;
    while (total < 256 * 1024) {
        size_t n = fread(buf, 1, sizeof(buf), f);
        if (n == 0) break;
        out.append(buf, n);
        total += n;
    }
    fclose(f);
    return out;
}

}  // namespace

extern "C" char const *ra2port_mod_menu_bg_path(void)
{
    static std::string cached_root;
    static std::string cached_path;
    static bool cached = false;

    const char *dir = ra2port::mod_dir();
    if (!dir || !*dir) return "";
    std::string root = dir;
    if (cached && cached_root == root) return cached_path.c_str();

    cached = true;
    cached_root = root;
    cached_path.clear();

    std::string defs_path = find_path_icase(root, "Resources/ClientDefinitions.ini");
    std::string theme_folder;
    if (!defs_path.empty()) {
        std::string text = read_small_text_file(defs_path);
        theme_folder = ra2port::mod_menu::parse_default_theme_folder(text);
    }

    std::vector<std::string> cands = ra2port::mod_menu::candidate_bg_paths(theme_folder);
    for (const std::string &rel : cands) {
        std::string hit = find_path_icase(root, rel);
        if (!hit.empty()) {
            cached_path = hit;
            fprintf(stderr, "mod: menu theme background %s\n", cached_path.c_str());
            return cached_path.c_str();
        }
    }

    // Fallback: scan one level inside Resources/ for any subfolder containing MainMenu/mainmenubg.png
    // (handles mods whose ClientDefinitions.ini points at a subfolder with spaces or alternate naming).
    std::string res_dir = find_child_icase(root, "Resources");
    if (!res_dir.empty()) {
        if (DIR *dp = opendir(res_dir.c_str())) {
            while (struct dirent *ent = readdir(dp)) {
                if (!ent->d_name[0] || strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0) continue;
                std::string sub = res_dir + "/" + ent->d_name;
                struct stat st;
                if (stat(sub.c_str(), &st) != 0 || !S_ISDIR(st.st_mode)) continue;
                std::string hit = find_path_icase(sub, "MainMenu/mainmenubg.png");
                if (hit.empty()) hit = find_path_icase(sub, "mainmenubg.png");
                if (!hit.empty()) {
                    cached_path = hit;
                    fprintf(stderr, "mod: menu theme background (discovered) %s\n", cached_path.c_str());
                    break;
                }
            }
            closedir(dp);
        }
    }
    return cached_path.c_str();
}

extern "C" char const *ra2port_mod_loading_bg_path(void)
{
    static std::string cached_root;
    static std::string cached_path;
    static bool cached = false;

    const char *dir = ra2port::mod_dir();
    if (!dir || !*dir) return "";
    std::string root = dir;
    if (cached && cached_root == root) return cached_path.c_str();

    cached = true;
    cached_root = root;
    cached_path.clear();

    std::string defs_path = find_path_icase(root, "Resources/ClientDefinitions.ini");
    std::string theme_folder;
    if (!defs_path.empty()) {
        std::string text = read_small_text_file(defs_path);
        theme_folder = ra2port::mod_menu::parse_default_theme_folder(text);
    }

    std::vector<std::string> cands = ra2port::mod_menu::candidate_loading_paths(theme_folder);
    for (const std::string &rel : cands) {
        std::string hit = find_path_icase(root, rel);
        if (!hit.empty()) {
            cached_path = hit;
            fprintf(stderr, "mod: loading screen background %s\n", cached_path.c_str());
            return cached_path.c_str();
        }
    }

    // Fallback: scan one level inside Resources/ for any subfolder containing loadingscreen.png.
    std::string res_dir = find_child_icase(root, "Resources");
    if (!res_dir.empty()) {
        if (DIR *dp = opendir(res_dir.c_str())) {
            while (struct dirent *ent = readdir(dp)) {
                if (!ent->d_name[0] || strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0) continue;
                std::string sub = res_dir + "/" + ent->d_name;
                struct stat st;
                if (stat(sub.c_str(), &st) != 0 || !S_ISDIR(st.st_mode)) continue;
                std::string hit = find_path_icase(sub, "loadingscreen.png");
                if (hit.empty()) hit = find_path_icase(sub, "MainMenu/loadingscreen.png");
                if (!hit.empty()) {
                    cached_path = hit;
                    fprintf(stderr, "mod: loading screen background (discovered) %s\n", cached_path.c_str());
                    break;
                }
            }
            closedir(dp);
        }
    }
    return cached_path.c_str();
}
