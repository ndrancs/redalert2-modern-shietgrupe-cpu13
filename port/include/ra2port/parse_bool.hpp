/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Strict parsing of the on/off settings and debug overrides (PLANTOMODS M0.2):
* only exact, case-insensitive boolean words count. An empty, unknown or
* misspelled value is rejected, never read as "on" (the old first-letter test
* accepted "off" as on). Shared by the engine host, the extension layer and
* host tests so they cannot disagree. */
#pragma once

#include <cctype>
#include <string>

namespace ra2port {

inline bool parse_bool(std::string const &text, bool *out)
{
    std::string v;
    v.reserve(text.size());
    for (char c : text) {
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n') continue;
        v.push_back((char)std::tolower((unsigned char)c));
    }
    if (v.empty()) return false;
    if (v == "on" || v == "true" || v == "yes" || v == "1") {
        if (out) *out = true;
        return true;
    }
    if (v == "off" || v == "false" || v == "no" || v == "0") {
        if (out) *out = false;
        return true;
    }
    return false;
}

}  // namespace ra2port
