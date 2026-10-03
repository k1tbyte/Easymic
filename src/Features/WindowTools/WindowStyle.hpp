#pragma once

#include <windows.h>

/// What can be changed on another process's window from outside. Setters block on the window's own thread: the
/// action worker only. A setter returns false when the window refused (elevated, gone, or of another build).
namespace WindowStyle {

    bool Pinned(HWND window);
    bool SetPinned(HWND window, bool on);

    bool Excluded(HWND window);
    bool SetExcluded(HWND window, bool on);

    bool ClickThrough(HWND window);
    bool SetClickThrough(HWND window, bool on);

    /// 100 for a window nobody tinted.
    int Opacity(HWND window);
    bool SetOpacity(HWND window, int percent);

    /// Alt+Tab and the taskbar: the tool-window style, which the shell reads only when the window is shown again.
    bool Hidden(HWND window);
    bool SetHidden(HWND window, bool hide);
}
