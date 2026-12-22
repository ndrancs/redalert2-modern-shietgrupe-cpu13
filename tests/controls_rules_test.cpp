// SPDX-License-Identifier: GPL-3.0-or-later
// Host regression test for port/include/ra2port/controls_rules.hpp: the second-tap
// matrix of the four control schemes (the engine glue in RA2 and YR calls it).
#include "../port/include/ra2port/controls_rules.hpp"

#include <cstdio>
#include <initializer_list>

using ra2port::controls::Scheme;
using ra2port::controls::SecondTap;
using ra2port::controls::second_tap;
using ra2port::controls::parse_scheme;
using ra2port::controls::uses_modern_mouse;

static int failures = 0;
#define CHECK(condition)                                                                 \
    do {                                                                                 \
        if (!(condition)) {                                                              \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition);     \
            ++failures;                                                                  \
        }                                                                                \
    } while (0)

int main()
{
    // Launcher values are the native scheme values; unrecognized input safely
    // falls back to Classic. Hybrid keeps Modern mouse semantics on pointer input.
    CHECK(parse_scheme("classic") == Scheme::Classic);
    CHECK(parse_scheme("modern") == Scheme::Modern);
    CHECK(parse_scheme("mobile") == Scheme::Mobile);
    CHECK(parse_scheme("hybrid") == Scheme::Hybrid);
    CHECK(parse_scheme("invalid") == Scheme::Classic);
    CHECK(!uses_modern_mouse(Scheme::Classic));
    CHECK(uses_modern_mouse(Scheme::Modern));
    CHECK(!uses_modern_mouse(Scheme::Mobile));
    CHECK(uses_modern_mouse(Scheme::Hybrid));

    // Classic and Modern keep their own mouse paths.
    for (bool again : {false, true})
        for (bool twice : {false, true})
            for (bool capable : {false, true}) {
                CHECK(second_tap(Scheme::Classic, again, twice, capable) == SecondTap::None);
                CHECK(second_tap(Scheme::Modern, again, twice, capable) == SecondTap::None);
            }

    // Mobile: deployment or nothing, never a type selection.
    CHECK(second_tap(Scheme::Mobile, true, true, true) == SecondTap::Deploy);
    CHECK(second_tap(Scheme::Mobile, true, false, true) == SecondTap::Deploy);
    CHECK(second_tap(Scheme::Mobile, false, true, true) == SecondTap::Swallow);
    CHECK(second_tap(Scheme::Mobile, true, true, false) == SecondTap::Swallow);
    CHECK(second_tap(Scheme::Mobile, false, false, false) == SecondTap::Swallow);

    // Hybrid: deployment takes precedence, then the double-tap type selection.
    CHECK(second_tap(Scheme::Hybrid, true, true, true) == SecondTap::Deploy);
    CHECK(second_tap(Scheme::Hybrid, true, false, true) == SecondTap::Deploy);
    CHECK(second_tap(Scheme::Hybrid, true, true, false) == SecondTap::TypeSelect);
    CHECK(second_tap(Scheme::Hybrid, false, true, false) == SecondTap::TypeSelect);
    CHECK(second_tap(Scheme::Hybrid, true, false, false) == SecondTap::Swallow);
    CHECK(second_tap(Scheme::Hybrid, false, false, true) == SecondTap::Swallow);

    if (failures) {
        std::fprintf(stderr, "%d controls check(s) failed\n", failures);
        return 1;
    }
    std::printf("controls rules: all checks passed\n");
    return 0;
}
