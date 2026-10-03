#include "DisplayAffinity.hpp"

#include "Injection.hpp"

namespace {

    struct RemoteParams {
        FARPROC SetWindowDisplayAffinity;
        HWND Window;
        DWORD Affinity;
    };

    /// Copied into another process: no CRT, no static, no call but through the pointers it was handed.
    VOID WINAPI _remoteSet(LPVOID raw) {
        const auto* params = static_cast<const RemoteParams*>(raw);
        reinterpret_cast<BOOL (WINAPI*)(HWND, DWORD)>(params->SetWindowDisplayAffinity)(params->Window,
                                                                                         params->Affinity);
    }
}

namespace DisplayAffinity {

    bool Set(const HWND window, const DWORD affinity) {
        DWORD pid = 0;
        GetWindowThreadProcessId(window, &pid);
        if (!pid) {
            return false;
        }
        if (pid == GetCurrentProcessId()) {
            return SetWindowDisplayAffinity(window, affinity);
        }

        const RemoteParams params{GetProcAddress(GetModuleHandleW(L"user32.dll"), "SetWindowDisplayAffinity"),
                                  window, affinity};
        DWORD now = 0;
        return InjectShellcode(pid, params, reinterpret_cast<PVOID>(&_remoteSet), true)
               && GetWindowDisplayAffinity(window, &now) && now == affinity;
    }
}
