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

bool is_valid_png_file(const std::string &path)
{
    if (path.empty()) return false;
    struct stat st;
    if (stat(path.c_str(), &st) != 0 || !S_ISREG(st.st_mode) || st.st_size < 8) return false;
    FILE *f = fopen(path.c_str(), "rb");
    if (!f) return false;
    unsigned char hdr[8];
    size_t n = fread(hdr, 1, sizeof(hdr), f);
    fclose(f);
    return ra2port::mod_menu::is_valid_png_header(hdr, n);
}

// Scans a directory for the largest valid .png file starting with prefix (case-insensitive).
std::string find_largest_png_prefix(const std::string &dir, const std::string &prefix)
{
    if (dir.empty()) return "";
    DIR *dp = opendir(dir.c_str());
    if (!dp) return "";
    std::string best;
    long long best_size = -1;
    while (struct dirent *ent = readdir(dp)) {
        if (!ent->d_name[0] || strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0) continue;
        std::string name = ent->d_name;
        if (!ra2port::mod_menu::starts_with_icase(name, prefix) ||
            !ra2port::mod_menu::ends_with_icase(name, ".png")) {
            continue;
        }
        std::string full = dir + "/" + name;
        struct stat st;
        if (stat(full.c_str(), &st) != 0 || !S_ISREG(st.st_mode) || st.st_size < 8) continue;
        if (static_cast<long long>(st.st_size) > best_size && is_valid_png_file(full)) {
            best = full;
            best_size = static_cast<long long>(st.st_size);
        }
    }
    closedir(dp);
    return best;
}

std::string find_dir_icase(const std::string &root, const std::string &rel)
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
    if (stat(cur.c_str(), &st) != 0 || !S_ISDIR(st.st_mode)) return "";
    return cur;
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
        if (is_valid_png_file(hit)) {
            cached_path = hit;
            fprintf(stderr, "mod: menu theme background %s\n", cached_path.c_str());
            return cached_path.c_str();
        }
    }

    // Fallback: search for variant mainmenubg*.png files (skips 0-byte placeholders like RotE's).
    std::vector<std::string> dirs;
    std::string norm_theme = ra2port::mod_menu::normalize_rel_slashes(theme_folder);
    if (!norm_theme.empty() && norm_theme.find("..") == std::string::npos) {
        dirs.push_back("Resources/" + norm_theme + "/MainMenu");
        dirs.push_back("Resources/" + norm_theme);
    }
    dirs.push_back("Resources/MainMenu");
    dirs.push_back("Resources");
    for (const std::string &drel : dirs) {
        std::string hit = find_largest_png_prefix(find_dir_icase(root, drel), "mainmenubg");
        if (!hit.empty()) {
            cached_path = hit;
            fprintf(stderr, "mod: menu theme background (variant) %s\n", cached_path.c_str());
            return cached_path.c_str();
        }
    }

    // Fallback: scan one level inside Resources/ for any subfolder containing valid mainmenubg*.png.
    std::string res_dir = find_child_icase(root, "Resources");
    if (!res_dir.empty()) {
        if (DIR *dp = opendir(res_dir.c_str())) {
            while (struct dirent *ent = readdir(dp)) {
                if (!ent->d_name[0] || strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0) continue;
                std::string sub = res_dir + "/" + ent->d_name;
                struct stat st;
                if (stat(sub.c_str(), &st) != 0 || !S_ISDIR(st.st_mode)) continue;
                std::string mm_sub = find_child_icase(sub, "MainMenu");
                std::string hit = find_path_icase(sub, "MainMenu/mainmenubg.png");
                if (!is_valid_png_file(hit)) hit = find_path_icase(sub, "mainmenubg.png");
                if (!is_valid_png_file(hit) && !mm_sub.empty()) hit = find_largest_png_prefix(mm_sub, "mainmenubg");
                if (!is_valid_png_file(hit)) hit = find_largest_png_prefix(sub, "mainmenubg");
                if (is_valid_png_file(hit)) {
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

extern "C" char const *ra2port_mod_lobby_bg_path(void)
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

    std::vector<std::string> cands = ra2port::mod_menu::candidate_lobby_bg_paths(theme_folder);
    for (const std::string &rel : cands) {
        std::string hit = find_path_icase(root, rel);
        if (is_valid_png_file(hit)) {
            cached_path = hit;
            fprintf(stderr, "mod: lobby theme background %s\n", cached_path.c_str());
            return cached_path.c_str();
        }
    }

    // Fallback: scan one level inside Resources/ for any theme subfolder containing gamelobbybg/optionsbg.
    std::string res_dir = find_child_icase(root, "Resources");
    if (!res_dir.empty()) {
        if (DIR *dp = opendir(res_dir.c_str())) {
            while (struct dirent *ent = readdir(dp)) {
                if (!ent->d_name[0] || strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0) continue;
                std::string sub = res_dir + "/" + ent->d_name;
                struct stat st;
                if (stat(sub.c_str(), &st) != 0 || !S_ISDIR(st.st_mode)) continue;
                std::string hit = find_path_icase(sub, "gamelobbybg.png");
                if (!is_valid_png_file(hit)) hit = find_path_icase(sub, "MainMenu/gamelobbybg.png");
                if (!is_valid_png_file(hit)) hit = find_path_icase(sub, "optionsbg.png");
                if (is_valid_png_file(hit)) {
                    cached_path = hit;
                    fprintf(stderr, "mod: lobby theme background (discovered) %s\n", cached_path.c_str());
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
        if (is_valid_png_file(hit)) {
            cached_path = hit;
            fprintf(stderr, "mod: loading screen background %s\n", cached_path.c_str());
            return cached_path.c_str();
        }
    }

    // Fallback: loading.png or loadingscreen*.png in theme/Resources folders.
    std::vector<std::string> dirs;
    std::string norm_theme = ra2port::mod_menu::normalize_rel_slashes(theme_folder);
    if (!norm_theme.empty() && norm_theme.find("..") == std::string::npos) {
        dirs.push_back("Resources/" + norm_theme);
        dirs.push_back("Resources/" + norm_theme + "/MainMenu");
    }
    dirs.push_back("Resources");
    dirs.push_back("Resources/MainMenu");
    for (const std::string &drel : dirs) {
        std::string dir_abs = find_dir_icase(root, drel);
        std::string hit = find_path_icase(dir_abs, "loading.png");
        if (!is_valid_png_file(hit)) hit = find_largest_png_prefix(dir_abs, "loadingscreen");
        if (is_valid_png_file(hit)) {
            cached_path = hit;
            fprintf(stderr, "mod: loading screen background (variant) %s\n", cached_path.c_str());
            return cached_path.c_str();
        }
    }

    // Fallback: scan one level inside Resources/ for any subfolder containing valid loadingscreen*.png / loading.png.
    std::string res_dir = find_child_icase(root, "Resources");
    if (!res_dir.empty()) {
        if (DIR *dp = opendir(res_dir.c_str())) {
            while (struct dirent *ent = readdir(dp)) {
                if (!ent->d_name[0] || strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0) continue;
                std::string sub = res_dir + "/" + ent->d_name;
                struct stat st;
                if (stat(sub.c_str(), &st) != 0 || !S_ISDIR(st.st_mode)) continue;
                std::string hit = find_path_icase(sub, "loadingscreen.png");
                if (!is_valid_png_file(hit)) hit = find_path_icase(sub, "MainMenu/loadingscreen.png");
                if (!is_valid_png_file(hit)) hit = find_path_icase(sub, "loading.png");
                if (!is_valid_png_file(hit)) hit = find_largest_png_prefix(sub, "loadingscreen");
                if (is_valid_png_file(hit)) {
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

namespace {

struct ModMenuThemeCache {
    bool loaded = false;
    std::string root;
    bool has_accent = false;
    unsigned char accent_r = 220;
    unsigned char accent_g = 190;
    unsigned char accent_b = 96;
    ra2port::mod_menu::MenuPalette palette;
    std::string button_idle[ra2port::mod_menu::BTN_COUNT];
    std::string button_hover[ra2port::mod_menu::BTN_COUNT];
};

ModMenuThemeCache g_menu_theme;

std::string resolve_theme_png(const std::string &root, const std::string &norm_theme, const std::string &rel)
{
    if (rel.empty() || rel.find("..") != std::string::npos) return "";
    if (!norm_theme.empty() && norm_theme.find("..") == std::string::npos) {
        std::string hit = find_path_icase(root, "Resources/" + norm_theme + "/" + rel);
        if (is_valid_png_file(hit)) return hit;
    }
    std::string hit = find_path_icase(root, "Resources/" + rel);
    if (is_valid_png_file(hit)) return hit;
    return "";
}

void ensure_menu_theme_loaded(const char *dir)
{
    std::string root = (dir && *dir) ? dir : "";
    if (g_menu_theme.loaded && g_menu_theme.root == root) return;
    g_menu_theme = ModMenuThemeCache{};
    g_menu_theme.loaded = true;
    g_menu_theme.root = root;
    if (root.empty()) return;

    std::string defs_path = find_path_icase(root, "Resources/ClientDefinitions.ini");
    std::string theme_folder;
    if (!defs_path.empty()) {
        theme_folder = ra2port::mod_menu::parse_default_theme_folder(read_small_text_file(defs_path));
    }
    std::string norm_theme = ra2port::mod_menu::normalize_rel_slashes(theme_folder);

    // Load GlobalThemeSettings.ini (base) then theme-specific DTACnCNetClient.ini (override).
    std::string global_ini = find_path_icase(root, "Resources/GlobalThemeSettings.ini");
    if (!global_ini.empty()) {
        ra2port::mod_menu::parse_theme_palette(read_small_text_file(global_ini), g_menu_theme.palette);
    }
    std::vector<std::string> dta_cands;
    if (!norm_theme.empty() && norm_theme.find("..") == std::string::npos) {
        dta_cands.push_back("Resources/" + norm_theme + "/DTACnCNetClient.ini");
    }
    dta_cands.push_back("Resources/DTACnCNetClient.ini");
    for (const std::string &rel : dta_cands) {
        std::string hit = find_path_icase(root, rel);
        if (!hit.empty()) {
            ra2port::mod_menu::parse_theme_palette(read_small_text_file(hit), g_menu_theme.palette);
            break;
        }
    }

    std::vector<std::string> mm_cands;
    if (!norm_theme.empty() && norm_theme.find("..") == std::string::npos) {
        mm_cands.push_back("Resources/" + norm_theme + "/MainMenu.ini");
        mm_cands.push_back("Resources/" + norm_theme + "/MainMenu/MainMenu.ini");
    }
    mm_cands.push_back("Resources/MainMenu.ini");
    mm_cands.push_back("Resources/MainMenu/MainMenu.ini");

    std::string mm_text;
    for (const std::string &rel : mm_cands) {
        std::string hit = find_path_icase(root, rel);
        if (!hit.empty()) {
            mm_text = read_small_text_file(hit);
            if (!mm_text.empty()) break;
        }
    }
    if (mm_text.empty()) return;

    g_menu_theme.has_accent = ra2port::mod_menu::parse_menu_accent_rgb(
        mm_text, g_menu_theme.accent_r, g_menu_theme.accent_g, g_menu_theme.accent_b);
    if (!g_menu_theme.palette.has_window_border && g_menu_theme.has_accent) {
        g_menu_theme.palette.window_border_r = g_menu_theme.accent_r;
        g_menu_theme.palette.window_border_g = g_menu_theme.accent_g;
        g_menu_theme.palette.window_border_b = g_menu_theme.accent_b;
    }

    ra2port::mod_menu::MenuButtonSpec specs[ra2port::mod_menu::BTN_COUNT];
    ra2port::mod_menu::parse_main_menu_buttons(mm_text, specs);

    int resolved_buttons = 0;
    for (int i = 0; i < ra2port::mod_menu::BTN_COUNT; ++i) {
        if (!ra2port::mod_menu::is_self_labeled_button_texture(specs[i])) continue;
        std::string idle = resolve_theme_png(root, norm_theme, specs[i].idle_rel);
        if (idle.empty()) continue;
        g_menu_theme.button_idle[i] = idle;
        std::string hover = resolve_theme_png(root, norm_theme, specs[i].hover_rel);
        g_menu_theme.button_hover[i] = hover.empty() ? idle : hover;
        ++resolved_buttons;
    }

    // If the mod ships self-labeled MainMenu button PNGs and has a matching MainMenu/back.png
    // (common in CnCNet themes even when [btnBack] lives in a sub-window INI), resolve it for Back.
    if (resolved_buttons > 0 && g_menu_theme.button_idle[ra2port::mod_menu::BTN_BACK].empty()) {
        std::string back_idle = resolve_theme_png(root, norm_theme, "MainMenu/back.png");
        if (!back_idle.empty()) {
            g_menu_theme.button_idle[ra2port::mod_menu::BTN_BACK] = back_idle;
            std::string back_hover = resolve_theme_png(root, norm_theme, "MainMenu/back_c.png");
            g_menu_theme.button_hover[ra2port::mod_menu::BTN_BACK] = back_hover.empty() ? back_idle : back_hover;
            ++resolved_buttons;
        }
    }

    if (resolved_buttons > 0) {
        fprintf(stderr, "mod: menu theme buttons ready (%d themed button graphics, accent=%u,%u,%u)\n",
                resolved_buttons, (unsigned)g_menu_theme.accent_r,
                (unsigned)g_menu_theme.accent_g, (unsigned)g_menu_theme.accent_b);
    }
}

}  // namespace

extern "C" int ra2port_mod_menu_accent_rgb(unsigned char *r, unsigned char *g, unsigned char *b)
{
    ensure_menu_theme_loaded(ra2port::mod_dir());
    if (!g_menu_theme.has_accent) return 0;
    if (r) *r = g_menu_theme.accent_r;
    if (g) *g = g_menu_theme.accent_g;
    if (b) *b = g_menu_theme.accent_b;
    return 1;
}

extern "C" void ra2port_mod_menu_palette(unsigned char *bg_rgb, unsigned char *panel_rgb,
                                         unsigned char *window_rgb, unsigned char *label_rgb)
{
    ensure_menu_theme_loaded(ra2port::mod_dir());
    const ra2port::mod_menu::MenuPalette &p = g_menu_theme.palette;
    if (bg_rgb) { bg_rgb[0] = p.bg_r; bg_rgb[1] = p.bg_g; bg_rgb[2] = p.bg_b; }
    if (panel_rgb) { panel_rgb[0] = p.panel_border_r; panel_rgb[1] = p.panel_border_g; panel_rgb[2] = p.panel_border_b; }
    if (window_rgb) { window_rgb[0] = p.window_border_r; window_rgb[1] = p.window_border_g; window_rgb[2] = p.window_border_b; }
    if (label_rgb) { label_rgb[0] = p.label_r; label_rgb[1] = p.label_g; label_rgb[2] = p.label_b; }
}

extern "C" char const *ra2port_mod_menu_button_path(int kind, int hovered)
{
    ensure_menu_theme_loaded(ra2port::mod_dir());
    if (kind < 0 || kind >= ra2port::mod_menu::BTN_COUNT) return "";
    return hovered ? g_menu_theme.button_hover[kind].c_str()
                   : g_menu_theme.button_idle[kind].c_str();
}
