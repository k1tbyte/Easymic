#pragma once

#include <windows.h>

/// MSVC gives no way to measure a function, so the copy takes more than any thread function needs.
inline constexpr SIZE_T ShellcodeSize = 2048;

/// A function of another architecture would run as garbage and take that process down.
inline bool _sameMachine(const HANDLE process) {
    const auto machineOf = [](const HANDLE handle) {
        USHORT guest = 0, host = 0;
        return IsWow64Process2(handle, &guest, &host) ? (guest ? guest : host) : USHORT{0};
    };
    const USHORT target = machineOf(process);
    return target && target == machineOf(GetCurrentProcess());
}

/// Runs a position-independent function with its parameters in another process; `returns` frees the copy once it ends.
/// Release builds only: a Debug build copies an incremental-link jump thunk instead of the function.
template<typename T>
inline bool InjectShellcode(DWORD pid, const T& params, PVOID function, bool returns) {
#ifdef _DEBUG
    return false;
#else
    const HANDLE process = OpenProcess(
        PROCESS_QUERY_LIMITED_INFORMATION | PROCESS_VM_OPERATION | PROCESS_VM_WRITE | PROCESS_VM_READ
            | PROCESS_CREATE_THREAD,
        FALSE, pid
    );
    if (!process) {
        return false;
    }
    if (!_sameMachine(process)) {
        CloseHandle(process);
        return false;
    }

    const auto code = static_cast<BYTE*>(VirtualAllocEx(process, nullptr, ShellcodeSize + sizeof(T),
                                                        MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    const HANDLE thread = code
                          && WriteProcessMemory(process, code, function, ShellcodeSize, nullptr)
                          && WriteProcessMemory(process, code + ShellcodeSize, &params, sizeof(T), nullptr)
        ? CreateRemoteThread(process, nullptr, 0, reinterpret_cast<LPTHREAD_START_ROUTINE>(code),
                             code + ShellcodeSize, 0, nullptr)
        : nullptr;

    if (code && (!thread || (returns && WaitForSingleObject(thread, 1000) == WAIT_OBJECT_0))) {
        VirtualFreeEx(process, code, 0, MEM_RELEASE);
    }
    if (thread) {
        CloseHandle(thread);
    }
    CloseHandle(process);
    return thread != nullptr;
#endif
}
