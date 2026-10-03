#include "Contexts.hpp"

#include <cwchar>
#include <windows.h>

#include "Platform/Windowing/Foreground.hpp"

namespace {

    /// The desktop and the taskbar are focus targets too, and our own windows are not the user's to pin.
    ContextTarget _focusedWindow() {
        const auto snapshot = Foreground::Current();
        const HWND window = snapshot ? snapshot->Window : nullptr;
        if (!window || !IsWindow(window) || window == GetShellWindow() || window == GetDesktopWindow()) {
            return 0;
        }

        DWORD pid = 0;
        GetWindowThreadProcessId(window, &pid);
        wchar_t name[32]{};
        GetClassNameW(window, name, 32);
        const bool shell = !std::wcscmp(name, L"Shell_TrayWnd") || !std::wcscmp(name, L"Shell_SecondaryTrayWnd")
                           || !std::wcscmp(name, L"WorkerW") || !std::wcscmp(name, L"Progman");
        return shell || pid == GetCurrentProcessId() ? 0 : reinterpret_cast<ContextTarget>(window);
    }
}

namespace Contexts {

    void Register() {
        Kinds.push_back({WindowKind, L"Window", &_focusedWindow});
    }
}
