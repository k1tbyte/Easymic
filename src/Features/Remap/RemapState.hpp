#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <string_view>

#include "Core/Input/Input.hpp"
#include "RemapTable.hpp"

/// The remap stage on the input thread: what the app was told for each key, and who holds each target.
class RemapState {
public:
    static constexpr std::string_view StageId = "remap";

    Input::Verdict OnKey(const Input::KeyEvent& event);
    /// Releases what is held, then takes the table.
    void Install(std::unique_ptr<RemapTable> table);
    void Reset();

private:
    struct Key {
        /// What this physical key sends, while it is held as a source; 0 otherwise.
        uint64_t Target = 0;
        /// Sources holding this key down as their target.
        uint16_t Owners = 0;
        /// Held on the keyboard or mouse and let through, so a combination counts it.
        bool Physical = false;
        /// The app was told it is up for a combination; it is given back with the last target.
        bool Lifted = false;
        /// The app believes it is down.
        bool Output = false;
        /// The app's down was ours, so the physical up must be ours too.
        bool Synthetic = false;
    };

    std::unique_ptr<RemapTable> _table;
    std::array<Key, 256> _keys{};
    /// Physical non-modifier keys in the order pressed; a release anywhere removes just that key.
    std::array<uint8_t, 256> _order{};
    uint16_t _count = 0;
    uint16_t _sources = 0;

    uint64_t Chord(uint8_t vk) const;
    const RemapTable::Rule* Find(uint8_t vk) const;
    void Physical(uint8_t vk, bool down);
    bool Output(uint8_t vk, bool down, bool synthetic = true);
    void Repeat(uint8_t vk) const;
    Input::Verdict Down(uint8_t vk, bool repeat);
    Input::Verdict Up(uint8_t vk);
    void Fire(uint8_t vk, const RemapTable::Rule& rule);
    void Release(uint8_t vk);
};
