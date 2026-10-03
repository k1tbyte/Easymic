#pragma once

#include <algorithm>
#include <cstdint>
#include <string_view>
#include <vector>

/// What an action works on, resolved once per press: an HWND for a window.
using ContextTarget = uintptr_t;

struct ContextKind {
    std::string_view Id;
    const wchar_t* Title;
    /// Zero: nothing of this kind is in focus, so its actions have nothing to work on.
    ContextTarget (*Resolve)();
};

/// Registered at startup only: an action keeps pointers into Kinds.
namespace Contexts {

    inline constexpr std::string_view WindowKind = "window";

    inline std::vector<ContextKind> Kinds;

    /// Adds the window kind.
    void Register();

    inline const ContextKind* Find(const std::string_view id) {
        const auto kind = std::ranges::find(Kinds, id, &ContextKind::Id);
        return kind == Kinds.end() ? nullptr : &*kind;
    }
}
