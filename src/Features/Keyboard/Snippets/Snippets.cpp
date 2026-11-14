#include "Snippets.hpp"

#include <algorithm>
#include <functional>
#include <string_view>

#include "Core/AppConfig.hpp"
#include "Features/Keyboard/Autocorrect/Tracker/TypedWord.hpp"
#include "Platform/Str.hpp"

namespace Snippets {

namespace {

    std::wstring _key(const Snippet& snippet) {
        return Str::Lower(Str::Utf8ToWide(snippet.Trigger));
    }

    void _trim(std::string& text) {
        constexpr std::string_view whitespace = " \t\r\n\f\v";
        const size_t start = text.find_first_not_of(whitespace);
        text = start == std::string::npos ? std::string{}
                                          : text.substr(start, text.find_last_not_of(whitespace) - start + 1);
    }
}

    bool Normalize(Snippet& snippet) {
        _trim(snippet.Trigger);
        const std::wstring trigger = Str::Utf8ToWide(snippet.Trigger);
        const std::wstring text = Str::Utf8ToWide(snippet.Text);
        return !trigger.empty() && trigger.size() <= TypedWord::MaxKeys
               && std::ranges::none_of(trigger, [](const wchar_t c) { return c <= L' ' || c == L'\x7f'; })
               && !text.empty() && text.size() <= MaxText
               && std::ranges::none_of(text, [](const wchar_t c) { return c < L' ' || c == L'\x7f'; });
    }

    bool Put(std::vector<Snippet>& snippets, Snippet snippet, const size_t replacing) {
        if (!Normalize(snippet)) {
            return false;
        }
        const bool editing = replacing < snippets.size();
        const std::wstring key = _key(snippet);
        for (size_t i = 0; i < snippets.size(); ++i) {
            if (i == replacing || _key(snippets[i]) != key) {
                continue;
            }
            const bool changed = snippets[i] != snippet;
            snippets[i] = std::move(snippet);
            if (editing) {
                snippets.erase(snippets.begin() + replacing);
                return true;
            }
            return changed;
        }
        if (!editing) {
            snippets.push_back(std::move(snippet));
        } else if (snippets[replacing] == snippet) {
            return false;
        } else {
            snippets[replacing] = std::move(snippet);
        }
        return true;
    }

    Compiled::Compiled(const std::vector<Snippet>& snippets, const SnippetKey expandOn)
        : _onTab(expandOn == SnippetKey::Tab) {
        _entries.reserve(snippets.size());
        // A hand-edited file may hold what the dialog refuses
        for (Snippet snippet : snippets) {
            if (Normalize(snippet)) {
                _entries.push_back({_key(snippet), Str::Utf8ToWide(snippet.Text)});
            }
        }
        std::ranges::stable_sort(_entries, std::less<std::wstring_view>{}, &Entry::Trigger);
    }

    const std::wstring* Compiled::Find(const Convert::LayoutTable& table, const std::span<const Convert::Key> word) const {
        if (_entries.empty() || word.size() > TypedWord::MaxKeys) {
            return nullptr;
        }
        wchar_t typed[TypedWord::MaxKeys];
        for (size_t i = 0; i < word.size(); ++i) {
            if (!(typed[i] = table.Char(word[i]))) {
                return nullptr;
            }
        }
        CharLowerBuffW(typed, static_cast<DWORD>(word.size()));
        const std::wstring_view view(typed, word.size());
        const auto it = std::ranges::lower_bound(_entries, view, std::less<std::wstring_view>{}, &Entry::Trigger);
        return it != _entries.end() && it->Trigger == view ? &it->Text : nullptr;
    }
}
