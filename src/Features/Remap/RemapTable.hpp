#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "Core/AppConfig.hpp"
#include "Core/Hotkeys/KeyChord.hpp"

/// The key a mask ends on: its last key, or a modifier alone; 0 for several modifiers alone or nothing.
inline uint8_t LastKey(const uint64_t mask) {
    if (const uint8_t vk = static_cast<uint8_t>(mask >> 8)) {
        return vk;
    }
    return ModifierVk(static_cast<uint8_t>(mask));
}

/// What a rule fires on: a key or mouse button, alone or pressed last in a combination, never a plain click (it
/// would take every click). A rule sends any keys and buttons pressed together.
inline bool IsTrigger(const uint64_t mask) {
    return LastKey(mask) && !IsPlainClick(mask);
}

/// The mask for a key alone, modifier or regular key.
inline constexpr uint64_t SingleChord(const uint8_t vk) {
    if (const uint8_t bit = ModifierBits[vk]) {
        return bit;
    }
    return SingleKey(vk);
}

struct StringHash {
    using is_transparent = void;
    size_t operator()(const std::string_view sv) const noexcept {
        return std::hash<std::string_view>{}(sv);
    }
    size_t operator()(const std::string& s) const noexcept {
        return (*this)(std::string_view{s});
    }
};

/// What each key or combination is sent as, everywhere and per app.
struct RemapTable {
    struct Rule {
        uint64_t From = 0;
        /// 0 leaves the keys alone: an app's rule onto itself switches the global one off there.
        uint64_t To = 0;
        /// A key alone fires under whatever else is held, which goes along; a combination only on exactly its keys.
        bool Single = false;
    };

    struct Scope {
        std::optional<Rule> Global;
        std::unordered_map<std::string, Rule, StringHash, std::equal_to<>> Apps;
    };

    struct Entry {
        std::unordered_map<uint64_t, Scope> Chords;
        /// At least one rule fires on this key.
        bool Any = false;
        /// Some rule names an app, so a press must read the foreground.
        bool Apps = false;
    };

    /// By the key a rule fires on.
    std::array<Entry, 256> Keys;
    /// At least one rule took.
    bool Any = false;
    /// A trigger or target names a mouse button, so the mouse hook is needed.
    bool Buttons = false;

    /// chord is what is held with vk pressed last; exe is lowercase, empty while the foreground app is unknown.
    /// A combination before the key alone, then the app's rule before every app's.
    const Rule* Find(uint8_t vk, uint64_t chord, std::string_view exe) const;

    /// A rule that does not parse into a trigger and a target is skipped; of two rules for one trigger and app the
    /// first wins.
    static std::unique_ptr<RemapTable> Build(std::span<const KeyRemap> rules);
};
