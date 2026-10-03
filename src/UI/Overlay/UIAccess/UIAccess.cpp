#include "UIAccess.hpp"

#include <algorithm>
#include <vector>
#include <tlhelp32.h>

#include "definitions.h"
#include "Windowing/Injection.hpp"

namespace {

struct ShellcodeWindowCreateParams {
    FARPROC pfCreateWindowExA;
    FARPROC pfGetMessageA;
    FARPROC pfTranslateMessage;
    FARPROC pfDispatchMessageA;
    DWORD exStyle;
    DWORD style;

    char className[64];
    char windowTitle[64];
};

VOID WINAPI WindowCreateRemoteThreadFunc(LPVOID lpParam) {
    const ShellcodeWindowCreateParams *params = (ShellcodeWindowCreateParams *) lpParam;

    typedef HWND (WINAPI *CreateWindowExA_t)(DWORD, LPCSTR, LPCSTR, DWORD, int, int, int, int, HWND, HMENU, HINSTANCE,
                                             LPVOID);
    typedef BOOL (WINAPI *GetMessageA_t)(LPMSG, HWND, UINT, UINT);
    typedef BOOL (WINAPI *TranslateMessage_t)(const MSG *);
    typedef LRESULT (WINAPI *DispatchMessageA_t)(const MSG *);

    auto fnCreateWindowExA = (CreateWindowExA_t) params->pfCreateWindowExA;
    auto fnGetMessageA = (GetMessageA_t) params->pfGetMessageA;
    auto fnTranslateMessage = (TranslateMessage_t) params->pfTranslateMessage;
    auto fnDispatchMessageA = (DispatchMessageA_t) params->pfDispatchMessageA;

    HWND hwnd = fnCreateWindowExA(
        params->exStyle,
        params->className,
        params->windowTitle,
        params->style,
        CW_USEDEFAULT, CW_USEDEFAULT, 0, 0,
        NULL, NULL, NULL, NULL
    );

    if (!hwnd) {
        return;
    }

    MSG msg;
    while (fnGetMessageA(&msg, NULL, 0, 0) > 0) {
        fnTranslateMessage(&msg);
        fnDispatchMessageA(&msg);
    }
}

BOOL InjectToProcess(DWORD pid, LPCSTR title, DWORD exStyle, DWORD style) {
    HMODULE hUser32 = GetModuleHandleA("user32.dll");

    ShellcodeWindowCreateParams params = {};
    params.pfCreateWindowExA = GetProcAddress(hUser32, "CreateWindowExA");
    params.pfGetMessageA = GetProcAddress(hUser32, "GetMessageA");
    params.pfTranslateMessage = GetProcAddress(hUser32, "TranslateMessage");
    params.pfDispatchMessageA = GetProcAddress(hUser32, "DispatchMessageA");
    params.style = style;
    params.exStyle = exStyle;

    strcpy_s(params.className, "Static");
    strcpy_s(params.windowTitle, title);

    return InjectShellcode(pid, params, (PVOID)WindowCreateRemoteThreadFunc, false);
}

bool IsUiAccessProcess(HANDLE hProcess) {
    HANDLE hToken;
    DWORD length;
    BOOL uiAccess = FALSE;

    if (OpenProcessToken(hProcess, TOKEN_QUERY, &hToken)) {
        if (GetTokenInformation(hToken, TokenUIAccess, &uiAccess, sizeof(uiAccess), &length)) {
            CloseHandle(hToken);
            return uiAccess == TRUE;
        }
        CloseHandle(hToken);
    }
    return false;
}

std::vector<DWORD> FindUiAccessProcesses() {
    std::vector<DWORD> processIds;
    PROCESSENTRY32W entry;
    entry.dwSize = sizeof(PROCESSENTRY32W);

    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE) {
        return processIds;
    }

    if (Process32FirstW(snapshot, &entry)) {
        do {
            auto processHandle = OpenProcess(
                PROCESS_QUERY_LIMITED_INFORMATION,
                FALSE,
                entry.th32ProcessID
            );

            if (!processHandle) {
                continue;
            }
            if (IsUiAccessProcess(processHandle)) {
                processIds.push_back(entry.th32ProcessID);
            }
            CloseHandle(processHandle);
        } while (Process32NextW(snapshot, &entry));
    }

    CloseHandle(snapshot);
    return processIds;
}

HWND FindWindowByTitle(const std::vector<DWORD>& pids, LPCSTR title) {
    struct Search {
        const std::vector<DWORD>& pids;
        LPCSTR title;
        HWND found;
    } search{pids, title, nullptr};

    EnumWindows([](HWND hWnd, LPARAM lParam) {
        auto& search = *reinterpret_cast<Search*>(lParam);
        DWORD windowPid;
        GetWindowThreadProcessId(hWnd, &windowPid);
        if (std::ranges::find(search.pids, windowPid) == search.pids.end()) {
            return TRUE;
        }

        CHAR windowTitle[255] = {};
        GetWindowTextA(hWnd, windowTitle, sizeof(windowTitle));
        if (strcmp(windowTitle, search.title) != 0) {
            return TRUE;
        }

        search.found = hWnd;
        return FALSE;
    }, reinterpret_cast<LPARAM>(&search));

    return search.found;
}

} // anonymous namespace

HWND UIAccess::GetOrCreateWindow(const char *key, DWORD exStyle, DWORD style) {
    const auto uiAccessPids = FindUiAccessProcesses();
    if (uiAccessPids.empty()) {
        LOG_ERROR("No UIAccess processes found");
        return nullptr;
    }

    if (const HWND existing = FindWindowByTitle(uiAccessPids, key)) {
        return existing;
    }

    if (!InjectToProcess(uiAccessPids[0], key, exStyle, style)) {
        LOG_ERROR("Failed to inject UIAccess process for window creation");
        return nullptr;
    }

    // The remote thread creates the window on its own time
    for (int attempt = 0; attempt < 10; ++attempt) {
        Sleep(50);
        if (const HWND created = FindWindowByTitle(uiAccessPids, key)) {
            return created;
        }
    }
    LOG_ERROR("UIAccess window did not appear");
    return nullptr;
}
