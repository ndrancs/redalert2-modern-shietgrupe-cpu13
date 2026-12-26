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

struct MenuPalette {
    unsigned char bg_r = 14, bg_g = 18, bg_b = 22;
    unsigned char panel_border_r = 140, panel_border_g = 155, panel_border_b = 165;
    unsigned char window_border_r = 220, window_border_g = 190, window_border_b = 96;
    unsigned char label_r = 245, label_g = 245, label_b = 235;
    bool has_window_border = false;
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

// Returns relative paths (from mod root) to search in priority order for lobby/skirmish/submenu backgrounds.
inline std::vector<std::string> candidate_lobby_bg_paths(const std::string &theme_folder)
{
    std::vector<std::string> out;
    std::string folder = normalize_rel_slashes(theme_folder);
    if (!folder.empty() && folder.find("..") == std::string::npos) {
        out.push_back("Resources/" + folder + "/gamelobbybg.png");
        out.push_back("Resources/" + folder + "/MainMenu/gamelobbybg.png");
        out.push_back("Resources/" + folder + "/skirmishbg.png");
        out.push_back("Resources/" + folder + "/optionsbg.png");
    }
    out.push_back("Resources/gamelobbybg.png");
    out.push_back("Resources/MainMenu/gamelobbybg.png");
    out.push_back("Resources/skirmishbg.png");
    out.push_back("Resources/optionsbg.png");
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

enum MenuButtonKind {
    BTN_CAMPAIGN = 0,
    BTN_LOAD_GAME = 1,
    BTN_SKIRMISH = 2,
    BTN_ONLINE = 3,
    BTN_LAN = 4,
    BTN_EXTRAS = 5,
    BTN_OPTIONS = 6,
    BTN_EXIT = 7,
    BTN_BACK = 8,
    BTN_COUNT = 9
};

struct MenuButtonSpec {
    std::string idle_rel;
    std::string hover_rel;
    bool has_explicit_text = false;
};

inline std::string path_basename_lower(const std::string &rel)
{
    std::string norm = normalize_rel_slashes(rel);
    size_t slash = norm.rfind('/');
    return lower_ascii(slash == std::string::npos ? norm : norm.substr(slash + 1));
}

// Generic blank button frames (where the PC client draws text on top) must NOT
// replace YR's labeled buttons, or button labels would disappear.
inline bool is_generic_button_frame_name(const std::string &rel)
{
    std::string base = path_basename_lower(rel);
    return base == "button.png" || base == "button_c.png"
        || base == "buttondis.png" || base == "buttondis_c.png"
        || base == "btn.png" || base == "btn_c.png";
}

// True when a MainMenu.ini button specifies a self-labeled texture (no Text= overlay
// and not a shared blank button frame).
inline bool is_self_labeled_button_texture(const MenuButtonSpec &spec)
{
    return !spec.idle_rel.empty()
        && !spec.has_explicit_text
        && !is_generic_button_frame_name(spec.idle_rel);
}

inline int main_menu_section_to_kind(const std::string &section_lower)
{
    if (section_lower == "btnnewcampaign") return BTN_CAMPAIGN;
    if (section_lower == "btnloadgame") return BTN_LOAD_GAME;
    if (section_lower == "btnskirmish") return BTN_SKIRMISH;
    if (section_lower == "btncncnet") return BTN_ONLINE;
    if (section_lower == "btnlan") return BTN_LAN;
    if (section_lower == "btnextras") return BTN_EXTRAS;
    if (section_lower == "btnoptions") return BTN_OPTIONS;
    if (section_lower == "btnexit") return BTN_EXIT;
    if (section_lower == "btnback") return BTN_BACK;
    return -1;
}

// Parses CnCNet MainMenu.ini button sections ([btnSkirmish], [btnOptions], etc.).
inline void parse_main_menu_buttons(const std::string &main_menu_ini, MenuButtonSpec out[BTN_COUNT])
{
    for (int i = 0; i < BTN_COUNT; ++i) out[i] = MenuButtonSpec{};
    int cur = -1;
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
                cur = main_menu_section_to_kind(sec);
            } else if (cur >= 0 && cur < BTN_COUNT) {
                size_t eq = line.find('=');
                if (eq != std::string::npos) {
                    std::string key = lower_ascii(trim_ascii(line.substr(0, eq)));
                    std::string val = trim_ascii(line.substr(eq + 1));
                    if (key == "idletexture") {
                        std::string norm = normalize_rel_slashes(val);
                        if (norm.find("..") == std::string::npos) out[cur].idle_rel = norm;
                    } else if (key == "hovertexture") {
                        std::string norm = normalize_rel_slashes(val);
                        if (norm.find("..") == std::string::npos) out[cur].hover_rel = norm;
                    } else if (key == "text") {
                        if (!val.empty()) out[cur].has_explicit_text = true;
                    }
                }
            }
        }
        if (nl == std::string::npos) break;
        pos = nl + 1;
    }
}

// Maps a YR sidebar dialog control ID to its CnCNet button kind, or -1 to keep
// the native YR button graphic (e.g. 0x683 "Single Player" and 0x7F5E one-game toggle).
inline int map_yr_button_to_menu_kind(int ctrl_id, bool is_main_menu)
{
    if (is_main_menu) {
        switch (ctrl_id) {
            case 0x684: return BTN_ONLINE;
            case 0x578: return BTN_LAN;
            case 0x686: return BTN_EXTRAS;
            case 0x55C: return BTN_OPTIONS;
            case 0x3EE: return BTN_EXIT;
            default: return -1;
        }
    }
    switch (ctrl_id) {
        case 0x688: return BTN_CAMPAIGN;
        case 0x689: return BTN_LOAD_GAME;
        case 0x579: return BTN_SKIRMISH;
        case 0x686: return BTN_BACK;
        case 0x55C: return BTN_OPTIONS;
        case 0x3EE: return BTN_EXIT;
        default: return -1;
    }
}

}  // namespace mod_menu
}  // namespace ra2port

// Parses "R,G,B" or "R,G,B,A" into RGB bytes (ignoring optional alpha).
inline bool parse_rgb_triplet(const std::string &val,
                              unsigned char &r, unsigned char &g, unsigned char &b)
{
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
    if (idx != 3) return false;
    r = static_cast<unsigned char>(vals[0]);
    g = static_cast<unsigned char>(vals[1]);
    b = static_cast<unsigned char>(vals[2]);
    return true;
}

// Parses [General] palette colors from GlobalThemeSettings.ini / DTACnCNetClient.ini,
// updating only keys present in ini_text so theme-specific INIs cleanly override global defaults.
inline void parse_theme_palette(const std::string &ini_text, MenuPalette &out)
{
    bool in_general = false;
    size_t pos = 0;
    while (pos <= ini_text.size()) {
        size_t nl = ini_text.find('\n', pos);
        std::string raw = (nl == std::string::npos)
            ? ini_text.substr(pos)
            : ini_text.substr(pos, nl - pos);
        std::string line = trim_ascii(strip_comment(raw));
        if (!line.empty()) {
            if (line.front() == '[' && line.back() == ']') {
                std::string sec = lower_ascii(trim_ascii(line.substr(1, line.size() - 2)));
                in_general = (sec == "general");
            } else if (in_general) {
                size_t eq = line.find('=');
                if (eq != std::string::npos) {
                    std::string key = lower_ascii(trim_ascii(line.substr(0, eq)));
                    std::string val = trim_ascii(line.substr(eq + 1));
                    unsigned char r = 0, g = 0, b = 0;
                    if (key == "altuibackgroundcolor" && parse_rgb_triplet(val, r, g, b)) {
                        out.bg_r = r; out.bg_g = g; out.bg_b = b;
                    } else if (key == "panelbordercolor" && parse_rgb_triplet(val, r, g, b)) {
                        out.panel_border_r = r; out.panel_border_g = g; out.panel_border_b = b;
                    } else if (key == "windowbordercolor" && parse_rgb_triplet(val, r, g, b)) {
                        out.window_border_r = r; out.window_border_g = g; out.window_border_b = b;
                        out.has_window_border = true;
                    } else if (key == "uilabelcolor" && parse_rgb_triplet(val, r, g, b)) {
                        out.label_r = r; out.label_g = g; out.label_b = b;
                    }
                }
            }
        }
        if (nl == std::string::npos) break;
        pos = nl + 1;
    }
}

// Unsupported Main Menu controls (Play Online / Network LAN) omitted from the custom mod sidebar.
inline bool is_unsupported_main_menu_button(int ctrl_id, bool is_main_menu)
{
    if (!is_main_menu) return false;
    return ctrl_id == 0x684 || ctrl_id == 0x578;
}

extern "C" char const *ra2port_mod_menu_bg_path(void);
extern "C" char const *ra2port_mod_lobby_bg_path(void);
extern "C" char const *ra2port_mod_loading_bg_path(void);
extern "C" int ra2port_mod_menu_accent_rgb(unsigned char *r, unsigned char *g, unsigned char *b);
extern "C" void ra2port_mod_menu_palette(unsigned char *bg_rgb, unsigned char *panel_rgb,
                                         unsigned char *window_rgb, unsigned char *label_rgb);
extern "C" char const *ra2port_mod_menu_button_path(int kind, int hovered);
