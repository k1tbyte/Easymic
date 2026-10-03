#pragma once

#include <functional>
#include <windows.h>

/// A small trackbar window at a point. UI thread; it runs its own message loop and returns once it loses the
/// focus or gets Enter or Escape.
namespace SliderPopup {

    /// `changed` follows every move. The loop does not stop the thread's other windows.
    void Run(POINT at, const wchar_t* title, int min, int max, int value, const std::function<void(int)>& changed);
}
