#pragma once

#include <string>
#include "Platform/Event.hpp"

/// Go through the LOG_* macros: they compile a level out of the build.
namespace Logger {

    enum class Level {
        Info,
        Warning,
        Error
    };

    void Log(Level level, const char* format, ...);

    std::string GetLogText();

    /// Raised after a line is written, with no lock held.
    inline Event<> OnLogAdded;
}
