// SPDX-License-Identifier: GPL-3.0-or-later
// The control schemes' second-tap rules, shared by the Red Alert 2 and Yuri's
// Revenge glue and unit-tested on a host (tests/controls_rules_test.cpp).
#pragma once

#include <string>

namespace ra2port {
namespace controls {

// The Enhancements "Control scheme" values, in their stored order.
enum class Scheme { Classic = 0, Modern = 1, Mobile = 2, Hybrid = 3 };

// Parse the launcher's persisted control profile. Unknown values are masked to
// Classic so a stale or malformed setting cannot enable an unintended scheme.
inline Scheme parse_scheme(const std::string &value)
{
    if (value == "modern") return Scheme::Modern;
    if (value == "mobile") return Scheme::Mobile;
    if (value == "hybrid") return Scheme::Hybrid;
    return Scheme::Classic;
}

inline bool uses_modern_mouse(Scheme scheme)
{
    return scheme == Scheme::Modern || scheme == Scheme::Hybrid;
}

// What a second tap on an already selected object means.
enum class SecondTap {
    None,        // Classic and Modern: their own paths decide
    Deploy,      // deploy or undeploy through the game's own command
    Swallow,     // nothing at all: no order, no type selection
    TypeSelect,  // Hybrid's double-tap type selection
};

// tap_again and double_tap are the user's settings; deploy_capable says the
// object's type can deploy at all (the game still decides whether it may now,
// and an attempt it refuses is swallowed, never turned into an order).
inline SecondTap second_tap(Scheme scheme, bool tap_again, bool double_tap, bool deploy_capable)
{
    if (scheme == Scheme::Mobile) {
        if (tap_again && deploy_capable) return SecondTap::Deploy;
        return SecondTap::Swallow;   // Mobile never selects a whole type
    }
    if (scheme == Scheme::Hybrid) {
        if (tap_again && deploy_capable) return SecondTap::Deploy;
        return double_tap ? SecondTap::TypeSelect : SecondTap::Swallow;
    }
    return SecondTap::None;
}

}  // namespace controls
}  // namespace ra2port
