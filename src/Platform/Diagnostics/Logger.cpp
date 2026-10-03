#include "Logger.hpp"

#include <cstdarg>
#include <cstdio>
#include <mutex>
#include <windows.h>

#include "Platform/File.hpp"

namespace Logger {

namespace {

    constexpr DWORD MaxLogSize = 5 * 1024 * 1024;

    std::wstring _path;
    std::mutex _mutex;
    std::once_flag _opened;

    /// The first call picks the file and starts it over once it has grown past MaxLogSize.
    void _open() {
        std::call_once(_opened, [] {
            _path = File::NextToExe(L"easylauncher.log");
            WIN32_FILE_ATTRIBUTE_DATA info;
            if (GetFileAttributesExW(_path.c_str(), GetFileExInfoStandard, &info)
                && (info.nFileSizeHigh || info.nFileSizeLow > MaxLogSize)) {
                DeleteFileW(_path.c_str());
            }
        });
    }

    const char* _levelName(const Level level) {
        switch (level) {
            case Level::Info:    return "INFO";
            case Level::Warning: return "WARN";
            default:             return "ERROR";
        }
    }

    std::string _format(const char* format, va_list args) {
        va_list copy;
        va_copy(copy, args);
        const int size = vsnprintf(nullptr, 0, format, copy);
        va_end(copy);
        if (size < 0) {
            return "Format error";
        }

        std::string result(size, '\0');
        vsnprintf(result.data(), size + 1, format, args);
        return result;
    }

} // anonymous namespace

void Log(const Level level, const char* format, ...) {
    va_list args;
    va_start(args, format);
    const std::string message = _format(format, args);
    va_end(args);

    SYSTEMTIME time;
    GetLocalTime(&time);
    char header[32];
    snprintf(header, sizeof(header), "[%04u-%02u-%02u %02u:%02u] [%s] ", time.wYear, time.wMonth, time.wDay,
             time.wHour, time.wMinute, _levelName(level));

    // CRLF: the log ends up in an edit control
    std::string line = header;
    for (const char c : message) {
        if (c == '\n') {
            line += '\r';
        }
        line += c;
    }
    line += "\r\n";

    _open();
    {
        std::lock_guard lock(_mutex);
        File::Write(_path.c_str(), line, true);
    }
    // No lock held: a subscriber that has to reach the UI thread would deadlock against the UI thread's own logging
    OnLogAdded();
}

std::string GetLogText() {
    _open();
    std::lock_guard lock(_mutex);
    return File::Read(_path.c_str()).value_or(std::string{});
}

}
