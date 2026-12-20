// SPDX-License-Identifier: GPL-3.0-or-later
// Host regression test for yr/combined/engine_teardown.hpp (the Android combined
// app's engine-scoped exit handlers, PLAN.md A06).
#include "../yr/combined/engine_teardown.hpp"

#include <cstdio>
#include <string>
#include <vector>

namespace et = engine_teardown;

static int failures = 0;
#define CHECK(condition)                                                                 \
    do {                                                                                 \
        if (!(condition)) {                                                              \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition);     \
            ++failures;                                                                  \
        }                                                                                \
    } while (0)

static std::vector<std::string> ran;
static std::vector<std::string> observed;
static void record_a(void *) { ran.push_back("a"); }
static void record_b(void *) { ran.push_back("b"); }
static void record_c(void *) { ran.push_back("c"); }
static void record_yr(void *) { ran.push_back("yr"); }
static void record_host(void *) { ran.push_back("host"); }
static void observe(et::Handler const &handler, int index, int count)
{
    CHECK(index >= 0 && index < count);
    observed.push_back(handler.call == record_c ? "c" : handler.call == record_b ? "b" :
                       handler.call == record_a ? "a" : handler.call == record_yr ? "yr" : "?");
}

static std::vector<std::string> forwarded;
static int real_register(void (*call)(void *), void *, void *)
{
    forwarded.push_back(call == record_host ? "host" : "?");
    return 0;
}

int main()
{
    et::set_real_register(real_register);

    int ra2_gen = et::enter(0);   // RA2
    et::register_handler(record_a, nullptr, nullptr);
    et::register_handler(record_b, nullptr, nullptr);
    et::register_handler(record_c, nullptr, nullptr);
    et::leave();
    int yr_gen = et::enter(1);   // YR
    et::register_handler(record_yr, nullptr, nullptr);
    et::leave();
    et::register_handler(record_host, nullptr, nullptr);   // the host: the C library's table

    CHECK(forwarded.size() == 1 && forwarded[0] == "host");

    CHECK(et::finalize(0, ra2_gen, observe) == 3);
    CHECK((observed == std::vector<std::string>{"c", "b", "a"}));
    CHECK((ran == std::vector<std::string>{"c", "b", "a"}));   // reverse order
    CHECK(et::finalize(0) == 0);                               // exactly once
    CHECK(ran.size() == 3);                                    // YR's handler untouched

    CHECK(et::finalize(1, yr_gen) == 1);
    CHECK((ran == std::vector<std::string>{"c", "b", "a", "yr"}));
    CHECK(et::finalize(1) == 0);

    if (failures) {
        std::fprintf(stderr, "%d engine teardown check(s) failed\n", failures);
        return 1;
    }
    std::printf("engine teardown: all checks passed\n");
    return 0;
}
