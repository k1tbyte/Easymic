#include "SliderPopup.hpp"

#include <algorithm>
#include <commctrl.h>
#include <string>

namespace {

    constexpr wchar_t ClassName[] = L"EasyLauncher.SliderPopup";
    enum : int { IdSlider = 1, IdLabel };

    struct State {
        const wchar_t* Title;
        const std::function<void(int)>& Changed;
        bool Open = true;
    };

    void _label(const HWND popup, const State& state, const int value) {
        SetDlgItemTextW(popup, IdLabel, (std::wstring(state.Title) + L": " + std::to_wstring(value)).c_str());
    }

    LRESULT CALLBACK _proc(const HWND popup, const UINT message, const WPARAM wParam, const LPARAM lParam) {
        auto* state = reinterpret_cast<State*>(GetWindowLongPtrW(popup, GWLP_USERDATA));
        if (message == WM_HSCROLL && state && LOWORD(wParam) != TB_ENDTRACK) {
            const auto value = static_cast<int>(SendDlgItemMessageW(popup, IdSlider, TBM_GETPOS, 0, 0));
            _label(popup, *state, value);
            state->Changed(value);
            return 0;
        }
        if (message == WM_ACTIVATE && LOWORD(wParam) == WA_INACTIVE && state) {
            state->Open = false;
            // Sent inside GetMessageW, which would wait on for the next posted message
            PostMessageW(popup, WM_NULL, 0, 0);
            return 0;
        }
        return DefWindowProcW(popup, message, wParam, lParam);
    }

    HWND _child(const HWND popup, const wchar_t* cls, const DWORD style, const RECT& at, const int id) {
        const HWND child = CreateWindowExW(0, cls, L"", WS_CHILD | WS_VISIBLE | style, at.left, at.top,
                                           at.right - at.left, at.bottom - at.top, popup,
                                           reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), nullptr, nullptr);
        SendMessageW(child, WM_SETFONT, reinterpret_cast<WPARAM>(GetStockObject(DEFAULT_GUI_FONT)), FALSE);
        return child;
    }
}

namespace SliderPopup {

    void Run(const POINT at, const wchar_t* title, const int min, const int max, const int value,
             const std::function<void(int)>& changed) {
        const INITCOMMONCONTROLSEX controls{sizeof controls, ICC_BAR_CLASSES};
        InitCommonControlsEx(&controls);
        const WNDCLASSW windowClass{.lpfnWndProc = _proc, .hInstance = GetModuleHandleW(nullptr),
                                    .hCursor = LoadCursorW(nullptr, IDC_ARROW),
                                    .hbrBackground = GetSysColorBrush(COLOR_BTNFACE), .lpszClassName = ClassName};
        if (!RegisterClassW(&windowClass) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
            return;
        }

        const UINT dpi = GetDpiForSystem();
        const auto scale = [dpi](const int units) { return MulDiv(units, static_cast<int>(dpi), 96); };
        const int width = scale(240), height = scale(54);
        MONITORINFO monitor{.cbSize = sizeof monitor};
        GetMonitorInfoW(MonitorFromPoint(at, MONITOR_DEFAULTTONEAREST), &monitor);
        const RECT& work = monitor.rcWork;
        const int x = std::clamp<int>(at.x, work.left, std::max<int>(work.left, work.right - width));
        const int y = std::clamp<int>(at.y, work.top, std::max<int>(work.top, work.bottom - height));

        const HWND popup = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST, ClassName, title, WS_POPUP | WS_BORDER,
                                           x, y, width, height, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
        if (!popup) {
            return;
        }

        State state{title, changed};
        SetWindowLongPtrW(popup, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(&state));
        _child(popup, WC_STATICW, SS_LEFT, {scale(8), scale(6), width - scale(16), scale(20)}, IdLabel);
        const HWND slider = _child(popup, TRACKBAR_CLASSW, TBS_HORZ | TBS_NOTICKS | WS_TABSTOP,
                                   {scale(4), scale(24), width - scale(12), scale(48)}, IdSlider);
        SendMessageW(slider, TBM_SETRANGE, FALSE, MAKELPARAM(min, max));
        SendMessageW(slider, TBM_SETPAGESIZE, 0, 10);
        SendMessageW(slider, TBM_SETPOS, TRUE, value);
        _label(popup, state, value);

        ShowWindow(popup, SW_SHOW);
        SetForegroundWindow(popup);
        SetFocus(slider);

        MSG message;
        BOOL got = TRUE;
        while (state.Open && (got = GetMessageW(&message, nullptr, 0, 0)) > 0) {
            if (message.message == WM_KEYDOWN && (message.wParam == VK_ESCAPE || message.wParam == VK_RETURN)) {
                break;
            }
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
        if (got == 0) {
            PostQuitMessage(static_cast<int>(message.wParam));
        }
        DestroyWindow(popup);
    }
}
