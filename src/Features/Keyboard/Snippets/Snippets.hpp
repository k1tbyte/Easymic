#pragma once

#include <span>
#include <string>
#include <vector>

#include "Features/Keyboard/Convert/LayoutTable.hpp"

struct Snippet;
enum class SnippetKey;

/// Words that expand into a text: the config holds them, the input thread a compiled snapshot.
namespace Snippets {

    /// Typed as two input events a character, all under one hold.
    inline constexpr size_t MaxText = 256;

    /// Trims the trigger; one token of up to TypedWord::MaxKeys. The text is one line of up to MaxText.
    bool Normalize(Snippet& snippet);
    /// `replacing` is the row being edited; a trigger lives once, the other row with it is taken over. False when nothing changed.
    bool Put(std::vector<Snippet>& snippets, Snippet snippet, size_t replacing = static_cast<size_t>(-1));

    class Compiled {
    public:
        Compiled() = default;
        Compiled(const std::vector<Snippet>& snippets, SnippetKey expandOn);

        bool Empty() const { return _entries.empty(); }
        bool OnTab() const { return _onTab; }

        /// Input thread, no allocation: the text of the snippet whose trigger `word` types on `table`, ignoring case.
        const std::wstring* Find(const Convert::LayoutTable& table, std::span<const Convert::Key> word) const;

    private:
        struct Entry {
            std::wstring Trigger;
            std::wstring Text;
        };
        /// Sorted by the lowercased trigger.
        std::vector<Entry> _entries;
        bool _onTab = false;
    };
}
