// SPDX-License-Identifier: GPL-3.0-or-later
// Host regression test for the capability contract (platform/sdl/capabilities.hpp)
// and the strict boolean parser (port/include/ra2port/parse_bool.hpp), PLANTOMODS
// M0.1/M0.2. CI builds it three ways: no capability defines (vanilla), -DRA2_CAP_PHOBOS
// (the standard APK) and both defines (the Ares+Phobos APK).
#include "capabilities.hpp"
#include "ra2port/parse_bool.hpp"

#include <cstdio>
#include <string>

namespace {

int failures = 0;
#define CHECK(condition)                                                                 \
    do {                                                                                 \
        if (!(condition)) {                                                              \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition);     \
            ++failures;                                                                  \
        }                                                                                \
    } while (0)

void test_parse_bool()
{
    using ra2port::parse_bool;
    bool v = true;
    CHECK(parse_bool("on", &v) && v);
    CHECK(parse_bool("OFF", &v) && !v);
    CHECK(parse_bool(" True ", &v) && v);
    CHECK(parse_bool("false", &v) && !v);
    CHECK(parse_bool("1", &v) && v);
    CHECK(parse_bool("0", &v) && !v);
    CHECK(parse_bool("Yes", &v) && v);
    CHECK(parse_bool("no", &v) && !v);
    // The old first-letter test took every one of these for "on".
    v = true;
    CHECK(!parse_bool("", &v));
    CHECK(!parse_bool("o", &v));
    CHECK(!parse_bool("of", &v));
    CHECK(!parse_bool("onf", &v));
    CHECK(!parse_bool("tru", &v));
    CHECK(!parse_bool("2", &v));
    CHECK(!parse_bool("enable", &v));
    CHECK(!parse_bool("maybe", &v));
}

void test_capabilities()
{
    ra2cap::Capabilities const &caps = ra2cap::build();
#if defined(RA2_CAP_PHOBOS)
    CHECK(caps.phobos);
#else
    CHECK(!caps.phobos);
#endif
#if defined(RA2_CAP_ARES)
    CHECK(caps.ares && caps.phobos);
#else
    CHECK(!caps.ares);
#endif
    if (caps.ares && caps.phobos) CHECK(ra2cap::mode(caps) == ra2cap::Mode::ares_phobos);
    else if (caps.phobos) CHECK(ra2cap::mode(caps) == ra2cap::Mode::phobos);
    else CHECK(ra2cap::mode(caps) == ra2cap::Mode::vanilla);
    // The descriptions are stable, machine-readable receipts.
    std::string text = ra2cap::describe(caps);
    CHECK(text.find(std::string("mode=") + ra2cap::mode_name(ra2cap::mode(caps))) == 0);
    CHECK(text.find(caps.phobos ? "phobos=1" : "phobos=0") != std::string::npos);
    CHECK(text.find(caps.ares ? "ares=1" : "ares=0") != std::string::npos);
}

}  // namespace

int main()
{
    test_parse_bool();
    test_capabilities();
    if (failures) {
        std::fprintf(stderr, "capabilities: %d check(s) failed\n", failures);
        return 1;
    }
    std::printf("capabilities (%s): all checks passed\n", ra2cap::mode_name(ra2cap::mode(ra2cap::build())));
    return 0;
}
