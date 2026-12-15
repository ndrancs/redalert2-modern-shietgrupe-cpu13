// SPDX-License-Identifier: GPL-3.0-or-later
// The extension foundation for mod capabilities ported from Ares and Phobos
// (docs/MOD-PORT-ROADMAP.md, gate M0). Their hook DLLs store per-object data in
// side tables; here the engine's classes are real source, so only two pieces are
// kept: the typed INI vocabulary and the named-type registries.
// Pure C++ (no game headers), so the host tests compile it alone.
#pragma once

#include <cstdlib>
#include <memory>
#include <string>
#include <vector>

namespace yr_ext {

// The INI source an extension reads from. The engine adapts CCINIClass to it; a
// host test uses a map. A missing key gives the empty string (the caller's default).
class IniSource {
public:
    virtual ~IniSource() = default;
    virtual std::string read(std::string const &section, std::string const &key) const = 0;
    // The keys of a section, in file order (for the [TypeLists] registries).
    virtual std::vector<std::string> entries(std::string const &section) const = 0;
};

// One typed INI field: the value read, or the C++ default when the key is absent.
// The special value "<none>" (Ares/Phobos convention) resets it to the default.
template <typename T>
struct Valueable {
    T value{};
    T initial{};        // what "<none>" and a bad value fall back to
    bool specified = false;
    explicit Valueable(T const &default_value = T{}) : value(default_value), initial(default_value) {}
    Valueable &read(IniSource const &ini, std::string const &section, std::string const &key);
    T const &get() const { return value; }
    operator T const &() const { return value; }
};

// A field that can be absent: no default of its own, the caller's fallback decides.
template <typename T>
struct Nullable {
    T value{};
    bool present = false;
    Nullable &read(IniSource const &ini, std::string const &section, std::string const &key);
    bool has_value() const { return present; }
    T const &get_or(T const &fallback) const { return present ? value : fallback; }
};

// A named type list from a main section ([ArmorTypes], [ShieldTypes], ...): each
// entry name=value makes (or finds) the type `name`. `none` is reserved and never
// created. Order is the file's, so indices are stable per run (not across edits).
template <typename T>
class Enumerable {
public:
    T &find_or_create(std::string const &name)
    {
        for (auto &item : items_)
            if (item->name == name) return *item;
        items_.push_back(std::make_unique<T>());
        items_.back()->name = name;
        return *items_.back();
    }
    T *find(std::string const &name) const
    {
        for (auto const &item : items_)
            if (item->name == name) return item.get();
        return nullptr;
    }
    T &at(size_t index) { return *items_[index]; }
    size_t size() const { return items_.size(); }
    void clear() { items_.clear(); }
    // Loads every entry of the section: name = the INI's value string.
    void load(IniSource const &ini, std::string const &section)
    {
        for (std::string const &name : ini.entries(section)) {
            if (name == "none") continue;
            T &item = find_or_create(name);
            on_load(item, ini.read(section, name));
        }
    }
    // A type's own fields from its value string ("name=..."? the section's value).
    void (*on_load)(T &, std::string const &) = nullptr;

private:
    std::vector<std::unique_ptr<T>> items_;
};

// ---- the readers ------------------------------------------------------------------
// Ares/Phobos spell booleans yes/no (also true/false, on/off, 1/0); anything else is
// the caller's fallback.
inline bool parse_bool(std::string const &text, bool fallback)
{
    if (text == "yes" || text == "true" || text == "on" || text == "1") return true;
    if (text == "no" || text == "false" || text == "off" || text == "0") return false;
    return fallback;
}
// Decimal or 0x hexadecimal; a bad number is the fallback, never zero by accident.
inline int parse_int(std::string const &text, int fallback)
{
    if (text.empty()) return fallback;
    char *end = nullptr;
    long value = strtol(text.c_str(), &end, 0);
    return end && *end == 0 ? (int)value : fallback;
}

template <>
inline Valueable<bool> &Valueable<bool>::read(IniSource const &ini, std::string const &section, std::string const &key)
{
    std::string text = ini.read(section, key);
    if (text == "<none>") { value = initial; specified = false; }
    else if (!text.empty()) { value = parse_bool(text, initial); specified = true; }
    return *this;
}

template <>
inline Valueable<int> &Valueable<int>::read(IniSource const &ini, std::string const &section, std::string const &key)
{
    std::string text = ini.read(section, key);
    if (text == "<none>") { value = initial; specified = false; }
    else if (!text.empty()) { value = parse_int(text, initial); specified = true; }
    return *this;
}

template <typename T>
Nullable<T> &Nullable<T>::read(IniSource const &ini, std::string const &section, std::string const &key)
{
    std::string text = ini.read(section, key);
    if (text == "<none>" || text.empty()) { present = false; }
    else { value = T{}; present = true; }   // the specializations below set the value
    return *this;
}

template <>
inline Nullable<int> &Nullable<int>::read(IniSource const &ini, std::string const &section, std::string const &key)
{
    std::string text = ini.read(section, key);
    if (text == "<none>" || text.empty()) { present = false; }
    else { value = parse_int(text, 0); present = true; }
    return *this;
}

}  // namespace yr_ext
