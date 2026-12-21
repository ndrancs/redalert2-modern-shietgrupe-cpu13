// SPDX-License-Identifier: GPL-3.0-or-later
// Engine-scoped exit handlers for the combined app on Android: bionic has no
// __cxa_finalize_ranges, so the handlers an engine registers (through the
// __cxa_atexit/atexit the combined library defines) are recorded with the engine
// generation whose code was running, and run newest-first, exactly once, when that
// generation ends. Registrations outside an engine go to the process's own table;
// when that table cannot be reached the registration FAILS (nonzero), it is never
// reported as success.
// Unit-tested on a host: tests/engine_teardown_test.cpp.
#pragma once
#include <mutex>
#include <vector>

namespace engine_teardown {

struct Handler { void (*call)(void *); void *arg; int engine; int generation; };
using Observer = void (*)(Handler const &, int index, int count);

struct State {
    std::vector<Handler> handlers;
    int running = -1;     // the engine whose code runs now; -1 for the host's
    int generation = 0;   // a new number per engine start
    int (*real_register)(void (*)(void *), void *, void *) = nullptr;   // the C library's
    std::mutex lock;
};

inline State &state()
{
    static State *s = new State;   // never destroyed: the process's last handlers use it
    return *s;
}

inline void set_real_register(int (*fn)(void (*)(void *), void *, void *)) { state().real_register = fn; }

// Opens an engine's ownership scope; returns its generation for finalize.
inline int enter(int engine)
{
    State &s = state();
    std::lock_guard<std::mutex> g(s.lock);
    s.running = engine;
    return ++s.generation;
}
inline void leave()
{
    State &s = state();
    std::lock_guard<std::mutex> g(s.lock);
    s.running = -1;
}

inline int register_handler(void (*call)(void *), void *arg, void *dso)
{
    State &s = state();
    int (*real)(void (*)(void *), void *, void *);
    {
        std::lock_guard<std::mutex> g(s.lock);
        if (s.running >= 0) {
            s.handlers.push_back(Handler{call, arg, s.running, s.generation});
            return 0;
        }
        real = s.real_register;
    }
    // The host's own registration: the C library's table, or a reported failure.
    return real ? real(call, arg, dso) : -1;
}

// Runs one engine generation's handlers, newest first, exactly once; how many ran.
// generation -1: every handler the engine still has (a process end).
inline int finalize(int engine, int generation = -1, Observer observer = nullptr)
{
    State &s = state();
    std::vector<Handler> mine;
    {
        std::lock_guard<std::mutex> g(s.lock);
        for (size_t i = 0; i < s.handlers.size();) {
            if (s.handlers[i].engine == engine && (generation < 0 || s.handlers[i].generation == generation)) {
                mine.push_back(s.handlers[i]);
                s.handlers.erase(s.handlers.begin() + i);
            } else {
                ++i;
            }
        }
    }
    for (size_t i = mine.size(); i-- > 0;) {
        if (observer) observer(mine[i], (int)i, (int)mine.size());
        mine[i].call(mine[i].arg);
    }
    return (int)mine.size();
}

}  // namespace engine_teardown
