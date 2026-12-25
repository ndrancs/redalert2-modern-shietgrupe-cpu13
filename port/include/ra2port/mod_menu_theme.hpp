// SPDX-License-Identifier: GPL-3.0-or-later
// Generic CnCNet/DTA client main-menu theme parser and candidate resolver.
// Zero mod hardcoding: reads Resources/ClientDefinitions.ini [Themes] and
// Resources/MainMenu.ini to locate each mod's own mainmenubg.png and accent RGB.
#pragma once

#include <string>
#include <vector>

namespace ra2port {
namespace mod_menu {

struct MenuThemeInfo {
    std::string theme_folder;  // relative to Resources/, e.g. "Theme_Default" (empty for root)
    bool has_accent = false;
    unsigned char accent_r = 255;
    unsigned char accent_g = 255;
    unsigned char accent_b = 255;
};

inline std::string trim_ascii(const std::string &s)
{
    size_t b = 0;
    size_t e = s.size();
    while (b < e && (s[b] == ' ' || s[b] == '\t' || s[b] == '\r' || s[b] == '\n')) ++b;
    while (e > b && (s[e - 1] == ' ' || s[e - 1] == '\t' || s[e - 1] == '\r' || s[e - 1] == '\n')) --e;
    return s.substr(b, e - b);
}

inline std::string strip_comment(const std::string &line)
{
    size_t semi = line.find(';');
    return semi == std::string::npos ? line : line.substr(0, semi);
}

inline std::string normalize_rel_slashes(const std::string &s)
{
    std::string out = s;
    for (char &c : out) {
        if (c == '\\') c = '/';
    }
    while (!out.empty() && out.front() == '/') out.erase(out.begin());
    while (!out.empty() && out.back() == '/') out.pop_back();
    return out;
}

inline std::string lower_ascii(const std::string &s)
{
    std::string out = s;
    for (char &c : out) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    return out;
}

// Parses the first entry in [Themes] from ClientDefinitions.ini:
// e.g. "0=Red-Resurrection,Theme_Default\" -> "Theme_Default"
//      "0=Mental Omega," -> ""
inline std::string parse_default_theme_folder(const std::string &client_defs_ini)
{
    bool in_themes = false;
    size_t pos = 0;
    while (pos <= client_defs_ini.size()) {
        size_t nl = client_defs_ini.find('\n', pos);
        std::string raw = (nl == std::string::npos)
            ? client_defs_ini.substr(pos)
            : client_defs_ini.substr(pos, nl - pos);
        std::string line = trim_ascii(strip_comment(raw));
        if (!line.empty()) {
            if (line.front() == '[' && line.back() == ']') {
                std::string sec = lower_ascii(trim_ascii(line.substr(1, line.size() - 2)));
                in_themes = (sec == "themes");
            } else if (in_themes) {
                size_t eq = line.find('=');
                if (eq != std::string::npos) {
                    std::string val = trim_ascii(line.substr(eq + 1));
                    size_t comma = val.find(',');
                    if (comma != std::string::npos) {
                        std::string folder = normalize_rel_slashes(trim_ascii(val.substr(comma + 1)));
                        if (folder.find("..") != std::string::npos) return "";
                        return folder;
                    }
                    return "";
                }
            }
        }
        if (nl == std::string::npos) break;
        pos = nl + 1;
    }
    return "";
}

// Parses ForeColor=R,G,B from [btnSkirmish] or [btnNewCampaign] in MainMenu.ini.
inline bool parse_menu_accent_rgb(const std::string &main_menu_ini,
                                  unsigned char &r, unsigned char &g, unsigned char &b)
{
    bool in_btn = false;
    size_t pos = 0;
    while (pos <= main_menu_ini.size()) {
        size_t nl = main_menu_ini.find('\n', pos);
        std::string raw = (nl == std::string::npos)
            ? main_menu_ini.substr(pos)
            : main_menu_ini.substr(pos, nl - pos);
        std::string line = trim_ascii(strip_comment(raw));
        if (!line.empty()) {
            if (line.front() == '[' && line.back() == ']') {
                std::string sec = lower_ascii(trim_ascii(line.substr(1, line.size() - 2)));
                in_btn = (sec == "btnskirmish" || sec == "btnnewcampaign");
            } else if (in_btn) {
                size_t eq = line.find('=');
                if (eq != std::string::npos) {
                    std::string key = lower_ascii(trim_ascii(line.substr(0, eq)));
                    if (key == "forecolor") {
                        std::string val = trim_ascii(line.substr(eq + 1));
                        int vals[3] = {0, 0, 0};
                        int idx = 0;
                        size_t vp = 0;
                        while (vp <= val.size() && idx < 3) {
                            size_t c = val.find(',', vp);
                            std::string part = trim_ascii(c == std::string::npos ? val.substr(vp) : val.substr(vp, c - vp));
                            if (part.empty()) break;
                            int num = 0;
                            bool ok = true;
                            for (char ch : part) {
                                if (ch < '0' || ch > '9') { ok = false; break; }
                                num = num * 10 + (ch - '0');
                            }
                            if (!ok) break;
                            if (num > 255) num = 255;
                            vals[idx++] = num;
                            if (c == std::string::npos) break;
                            vp = c + 1;
                        }
                        if (idx == 3) {
                            r = static_cast<unsigned char>(vals[0]);
                            g = static_cast<unsigned char>(vals[1]);
                            b = static_cast<unsigned char>(vals[2]);
                            return true;
                        }
                    }
                }
            }
        }
        if (nl == std::string::npos) break;
        pos = nl + 1;
    }
    return false;
}

// Returns relative paths (from mod root) to search in priority order for mainmenubg.png.
inline std::vector<std::string> candidate_bg_paths(const std::string &theme_folder)
{
    std::vector<std::string> out;
    std::string folder = normalize_rel_slashes(theme_folder);
    if (!folder.empty() && folder.find("..") == std::string::npos) {
        out.push_back("Resources/" + folder + "/MainMenu/mainmenubg.png");
        out.push_back("Resources/" + folder + "/mainmenubg.png");
    }
    out.push_back("Resources/MainMenu/mainmenubg.png");
    out.push_back("Resources/mainmenubg.png");
    return out;
}

// Returns relative paths (from mod root) to search in priority order for loadingscreen.png.
inline std::vector<std::string> candidate_loading_paths(const std::string &theme_folder)
{
    std::vector<std::string> out;
    std::string folder = normalize_rel_slashes(theme_folder);
    if (!folder.empty() && folder.find("..") == std::string::npos) {
        out.push_back("Resources/" + folder + "/loadingscreen.png");
        out.push_back("Resources/" + folder + "/MainMenu/loadingscreen.png");
    }
    out.push_back("Resources/loadingscreen.png");
    out.push_back("Resources/MainMenu/loadingscreen.png");
    out.push_back("loadingscreen.png");
    return out;
}

// Returns true when bytes starts with the 8-byte PNG signature.
inline bool is_valid_png_header(const unsigned char *bytes, size_t len)
{
    if (!bytes || len < 8) return false;
    static const unsigned char kPngSig[8] = {0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A};
    for (size_t i = 0; i < 8; ++i) {
        if (bytes[i] != kPngSig[i]) return false;
    }
    return true;
}

inline bool starts_with_icase(const std::string &s, const std::string &prefix)
{
    if (s.size() < prefix.size()) return false;
    return lower_ascii(s.substr(0, prefix.size())) == lower_ascii(prefix);
}

inline bool ends_with_icase(const std::string &s, const std::string &suffix)
{
    if (s.size() < suffix.size()) return false;
    return lower_ascii(s.substr(s.size() - suffix.size())) == lower_ascii(suffix);
}

}  // namespace mod_menu
}  // namespace ra2port

extern "C" char const *ra2port_mod_menu_bg_path(void);
extern "C" char const *ra2port_mod_loading_bg_path(void);
