/* SPDX-License-Identifier: GPL-3.0-or-later */
/* What this binary actually contains (PLANTOMODS M0.1). One capability
* descriptor for the launcher and the engine, derived from the compile
* definitions the build really used - never from a CI label or a hand-edited
* Java boolean. The YR units and host objects get RA2_CAP_PHOBOS (the native
* layer is compiled into every YR build); RA2_CAP_ARES is defined only when an
* extension tree advertising RA2_HAVE_ARES is linked in. The RA2 engine's host
* objects get neither. Host-tested by tests/capabilities_test.cpp. */
#pragma once

#include <string>

#ifndef RA2_PHOBOS_REVISION
#define RA2_PHOBOS_REVISION "6878a4949cc54e19cf998b7b7656091779485d0f"
#endif
#ifndef RA2_ARES_REVISION
#define RA2_ARES_REVISION "unknown"
#endif

namespace ra2cap {

enum class Mode { vanilla, phobos, ares_phobos };

struct Capabilities {
    bool phobos = false;   // the native Phobos layer is linked into this engine
    bool ares = false;     // the Ares extension is linked into this engine
    char const *phobos_revision = RA2_PHOBOS_REVISION;
    char const *ares_revision = RA2_ARES_REVISION;
};

inline Capabilities const &build()
{
    static Capabilities const caps = [] {
        Capabilities c;
#ifdef RA2_CAP_PHOBOS
        c.phobos = true;
#else
        c.phobos_revision = "";
#endif
#ifdef RA2_CAP_ARES
        c.ares = true;
#else
        c.ares_revision = "";
#endif
        return c;
    }();
    return caps;
}

inline Mode mode(Capabilities const &caps)
{
    if (caps.ares && caps.phobos) return Mode::ares_phobos;
    if (caps.phobos) return Mode::phobos;
    return Mode::vanilla;
}

inline char const *mode_name(Mode mode)
{
    switch (mode) {
    case Mode::ares_phobos: return "ares_phobos";
    case Mode::phobos: return "phobos";
    case Mode::vanilla: return "vanilla";
    }
    return "vanilla";
}

/* "mode=phobos phobos=1 ares=0" for the session receipt and the native probe. */
inline std::string describe(Capabilities const &caps)
{
    std::string out = "mode=";
    out += mode_name(mode(caps));
    out += caps.phobos ? " phobos=1" : " phobos=0";
    out += caps.ares ? " ares=1" : " ares=0";
    return out;
}

}  // namespace ra2cap
