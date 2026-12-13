// SPDX-License-Identifier: GPL-3.0-or-later
// Engine-scoped exit handlers for the combined app on Android: bionic has no
// __cxa_finalize_ranges, so the handlers an engine registers (through the
// __cxa_atexit/atexit the combined library defines) are recorded with the engine
// whose code was running, and run newest-first, exactly once, when that engine
// ends. Registrations outside an engine go to the process's own table.
// Unit-tested on a host: tests/engine_teardown_test.cpp.
#pragma once
#include <mutex>
#include <vector>

namespace engine_teardown {

struct Handler { void (*call)(void *); void *arg; int engine; };

struct State {
    std::vector<Handler> handlers;
    int running = -1;   // the engine whose code runs now; -1 for the host's
    int (*real_register)(void (*)(void *), void *, void *) = nullptr;   // the C library's
    std::mutex lock;
};

inline State &state()
{
    static State *s = new State;   // never destroyed: the process's last handlers use it
    return *s;
}

inline void set_real_register(int (*fn)(void (*)(void *), void *, void *)) { state().real_register = fn; }
inline void enter(int engine) { state().running = engine; }
inline void leave() { state().running = -1; }

inline int register_handler(void (*call)(void *), void *arg, void *dso)
{
    State &s = state();
    {
        std::lock_guard<std::mutex> g(s.lock);
        if (s.running >= 0) {
            s.handlers.push_back(Handler{call, arg, s.running});
            return 0;
        }
    }
    return s.real_register ? s.real_register(call, arg, dso) : 0;
}

// Runs one engine's handlers, newest first, exactly once; true when any ran.
inline bool finalize(int engine)
{
    State &s = state();
    std::vector<Handler> mine;
    {
        std::lock_guard<std::mutex> g(s.lock);
        for (size_t i = 0; i < s.handlers.size();) {
            if (s.handlers[i].engine == engine) {
                mine.push_back(s.handlers[i]);
                s.handlers.erase(s.handlers.begin() + i);
            } else {
                ++i;
            }
        }
    }
    for (size_t i = mine.size(); i-- > 0;) mine[i].call(mine[i].arg);
    return !mine.empty();
}

}  // namespace engine_teardown