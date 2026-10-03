#include "WindowStyle.hpp"

#include <algorithm>

#include "Platform/Windowing/DisplayAffinity.hpp"

namespace {

    LONG_PTR _exStyle(const HWND window) {
        return GetWindowLongPtrW(window, GWL_EXSTYLE);
    }

    /// The call returns the old style, so zero alone does not tell a failure.
    bool _setExStyle(const HWND window, const LONG_PTR style) {
        SetLastError(0);
        return SetWindowLongPtrW(window, GWL_EXSTYLE, style) != 0 || GetLastError() == 0;
    }

    /// A layered window draws nothing until its attributes are set once.
    bool _layer(const HWND window) {
        const LONG_PTR style = _exStyle(window);
        return (style & WS_EX_LAYERED)
               || (_setExStyle(window, style | WS_EX_LAYERED) && SetLayeredWindowAttributes(window, 0, 255, LWA_ALPHA));
    }

    /// A layered window neither tinted nor let clicks through costs the compositor for nothing.
    void _unlayerIfPlain(const HWND window) {
        BYTE alpha = 0;
        DWORD flags = 0;
        const LONG_PTR style = _exStyle(window);
        if ((style & WS_EX_LAYERED) && !(style & WS_EX_TRANSPARENT)
            && GetLayeredWindowAttributes(window, nullptr, &alpha, &flags) && flags == LWA_ALPHA && alpha == 255) {
            _setExStyle(window, style & ~WS_EX_LAYERED);
        }
    }
}

namespace WindowStyle {

    bool Pinned(const HWND window) {
        return _exStyle(window) & WS_EX_TOPMOST;
    }

    bool SetPinned(const HWND window, const bool on) {
        return SetWindowPos(window, on ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0,
                            SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    }

    bool Excluded(const HWND window) {
        DWORD affinity = WDA_NONE;
        return GetWindowDisplayAffinity(window, &affinity) && affinity != WDA_NONE;
    }

    bool SetExcluded(const HWND window, const bool on) {
        return DisplayAffinity::Set(window, on ? WDA_EXCLUDEFROMCAPTURE : WDA_NONE);
    }

    bool ClickThrough(const HWND window) {
        return _exStyle(window) & WS_EX_TRANSPARENT;
    }

    bool SetClickThrough(const HWND window, const bool on) {
        if (on) {
            return _layer(window) && _setExStyle(window, _exStyle(window) | WS_EX_TRANSPARENT);
        }
        const bool done = _setExStyle(window, _exStyle(window) & ~WS_EX_TRANSPARENT);
        _unlayerIfPlain(window);
        return done;
    }

    int Opacity(const HWND window) {
        BYTE alpha = 255;
        DWORD flags = 0;
        return GetLayeredWindowAttributes(window, nullptr, &alpha, &flags) && (flags & LWA_ALPHA)
                   ? (alpha * 100 + 127) / 255 : 100;
    }

    bool SetOpacity(const HWND window, const int percent) {
        const auto alpha = static_cast<BYTE>((std::clamp(percent, 0, 100) * 255 + 50) / 100);
        if (alpha == 255 && !(_exStyle(window) & WS_EX_LAYERED)) {
            return true;
        }
        if (!_layer(window) || !SetLayeredWindowAttributes(window, 0, alpha, LWA_ALPHA)) {
            return false;
        }
        if (alpha == 255) {
            _unlayerIfPlain(window);
        }
        return true;
    }

    bool Hidden(const HWND window) {
        const LONG_PTR style = _exStyle(window);
        return (style & WS_EX_TOOLWINDOW) && !(style & WS_EX_APPWINDOW);
    }

    bool SetHidden(const HWND window, const bool hide) {
        const LONG_PTR style = _exStyle(window);
        const bool visible = IsWindowVisible(window);
        const bool focused = GetForegroundWindow() == window;
        if (visible) {
            ShowWindow(window, SW_HIDE);
        }
        const bool done = _setExStyle(window, hide ? (style | WS_EX_TOOLWINDOW) & ~WS_EX_APPWINDOW
                                                   : style & ~WS_EX_TOOLWINDOW);
        if (visible) {
            ShowWindow(window, SW_SHOWNA);
            if (focused) {
                SetForegroundWindow(window);
            }
        }
        return done;
    }
}
