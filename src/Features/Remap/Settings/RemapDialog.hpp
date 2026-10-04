#pragma once

#include <windows.h>

#include <span>

struct Binding;
struct KeyRemap;

namespace RemapDialog {

    /// Edits a copy: true once saved, and only then is `rule` written. A trigger that is also a hotkey is noted.
    bool Show(HWND owner, KeyRemap& rule, std::span<const Binding> hotkeys);
}
