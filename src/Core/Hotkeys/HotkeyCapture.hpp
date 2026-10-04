#pragma once

#include <windows.h>

#include <cstdint>
#include <functional>
#include <optional>

namespace HotkeyCapture {

    /// Past every other WM_APP message the windows that host a capture handle.
    inline constexpr UINT WM_CAPTURE_PREVIEW = WM_APP + 100;
    inline constexpr UINT WM_CAPTURE_DONE = WM_APP + 101;

    struct Options {
        /// Off: ESC alone is bound like any other key.
        bool EscapeClears = true;
        /// On: a plain left or right click is captured and eaten, not passed to the dialog.
        bool PlainClicks = false;
    };

    /// The final combination; 0 when cleared with ESC, none when a plain click ended the capture (it went on to
    /// whatever was clicked).
    using DoneCallback = std::function<void(std::optional<uint64_t> mask)>;

    /// Before Input::Start.
    void Register();

    bool IsActive();
    /// What has been typed so far, for the window handling WM_CAPTURE_PREVIEW.
    uint64_t CapturedMask();

    bool Start(HWND target, DoneCallback done, Options options = {});
    /// WM_CAPTURE_DONE handler: the only place a running capture may be torn down.
    void Finish();
    /// A capture still running when its window goes away.
    void Cancel();
}
