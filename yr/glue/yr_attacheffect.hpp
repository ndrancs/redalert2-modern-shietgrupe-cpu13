// SPDX-License-Identifier: GPL-3.0-or-later
// AttachEffect (from Ares and Phobos): a timed effect a techno carries, with stat
// multipliers, stacking and groups. This is the model only (the types, the list and
// the effective multipliers); the engine applies it on update and damage later.
// Pure C++ (no game headers), host-tested by tests/yr_attacheffect_test.cpp.
#pragma once

#include <algorithm>
#include <string>
#include <vector>

namespace yr_ext {

// One AttachEffect type ([AttachEffectTypes] in Phobos): its duration and limits
// and what it multiplies while attached.
struct AttachEffectType {
    std::string name;
    int duration = 0;          // frames; negative: until removed
    int max_stack = 1;         // how many of this type may be attached at once
    int group = -1;            // same non-negative group: the newest replaces the older ones
    double firepower = 1.0;
    double armor = 1.0;
    double speed = 1.0;
    double rof = 1.0;
    bool disable_weapons = false;
    std::string animation;    // Animation: one anim shown while the effect is on
    std::vector<std::string> cumulative_animations; // CumulativeAnimations: one per stack level
};

// One attached effect: its type and the frames left (negative: no limit).
struct AttachedEffect {
    AttachEffectType const *type = nullptr;
    int remaining = 0;
};

// The effects on one techno.
class AttachEffectList {
public:
    // Attaches the type for duration frames (0: the type's own). Stacking is capped
    // by max_stack (a further one refreshes the oldest's duration), and a grouped
    // type removes the older effects of its group first.
    void attach(AttachEffectType const *type, int duration = 0)
    {
        if (!type) return;
        if (duration <= 0) duration = type->duration;
        int same = 0;
        for (AttachedEffect const &e : effects_) if (e.type == type) ++same;
        if (same >= (type->max_stack > 0 ? type->max_stack : 1)) {
            for (AttachedEffect &e : effects_)
                if (e.type == type) {
                    if (e.remaining >= 0 && duration > e.remaining) e.remaining = duration;
                    break;
                }
            return;
        }
        if (type->group >= 0) {
            effects_.erase(std::remove_if(effects_.begin(), effects_.end(),
                                          [&](AttachedEffect const &e) { return e.type->group == type->group; }),
                           effects_.end());
        }
        effects_.push_back(AttachedEffect{type, duration});
    }
    // One game frame: the durations fall, the expired go.
    void update()
    {
        for (AttachedEffect &e : effects_)
            if (e.remaining > 0) --e.remaining;
        effects_.erase(std::remove_if(effects_.begin(), effects_.end(),
                                      [](AttachedEffect const &e) { return e.remaining == 0; }),
                       effects_.end());
    }
    void clear() { effects_.clear(); }
    // Drops every entry of one type and returns how many went (a type
    // conversion replaces its own effect; others stay, PLANTOMODS M1).
    int remove_type(AttachEffectType const *type)
    {
        size_t before = effects_.size();
        effects_.erase(std::remove_if(effects_.begin(), effects_.end(),
                                      [&](AttachedEffect const &e) { return e.type == type; }),
                       effects_.end());
        return (int)(before - effects_.size());
    }
    // Drops every entry in a non-negative group and returns how many went.
    int remove_group(int group)
    {
        if (group < 0) return 0;
        size_t before = effects_.size();
        effects_.erase(std::remove_if(effects_.begin(), effects_.end(),
                                      [group](AttachedEffect const &e) { return e.type->group == group; }),
                       effects_.end());
        return (int)(before - effects_.size());
    }
    int count() const { return (int)effects_.size(); }
    AttachedEffect const &at(int i) const { return effects_[i]; }
    // The product of the active types' multipliers (each attached entry counts).
    double firepower() const { return product([](AttachEffectType const &t) { return t.firepower; }); }
    double armor() const { return product([](AttachEffectType const &t) { return t.armor; }); }
    double speed() const { return product([](AttachEffectType const &t) { return t.speed; }); }
    double rof() const { return product([](AttachEffectType const &t) { return t.rof; }); }
    bool weapons_disabled() const
    {
        for (AttachedEffect const &e : effects_)
            if (e.type->disable_weapons) return true;
        return false;
    }

private:
    template <typename F>
    double product(F field) const
    {
        double value = 1.0;
        for (AttachedEffect const &e : effects_) value *= field(*e.type);
        return value;
    }
    std::vector<AttachedEffect> effects_;
};

// The animation names the list's effects ask for, once each: the engine keeps
// one anim per name and removes it when the last effect naming it goes
// (Phobos AttachEffectClass::CreateAnim/RemoveAnim, one anim per type name).
// A type with CumulativeAnimations uses the entry for its stack count (the last
// entry repeats), so a change of count changes the name.
inline std::vector<std::string> effect_animations(AttachEffectList const &list)
{
    std::vector<std::string> names;
    std::vector<AttachEffectType const *> seen;
    for (int i = 0; i < list.count(); ++i) {
        AttachEffectType const *type = list.at(i).type;
        if (!type) continue;
        if (std::find(seen.begin(), seen.end(), type) != seen.end()) continue;
        seen.push_back(type);
        std::string name = type->animation;
        if (!type->cumulative_animations.empty()) {
            int count = 0;
            for (int j = 0; j < list.count(); ++j)
                if (list.at(j).type == type) ++count;
            size_t index = count > 0 ? (size_t)(count - 1) : 0;
            if (index >= type->cumulative_animations.size()) index = type->cumulative_animations.size() - 1;
            name = type->cumulative_animations[index];
        }
        if (!name.empty() && std::find(names.begin(), names.end(), name) == names.end()) names.push_back(name);
    }
    return names;
}

}  // namespace yr_ext
