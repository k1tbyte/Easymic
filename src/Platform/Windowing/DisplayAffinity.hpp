#pragma once

#include <windows.h>

namespace DisplayAffinity {

    /// A WDA_* value. The call refuses another process's window, so it runs inside that process instead.
    /// True once the window reports the value.
    bool Set(HWND window, DWORD affinity);
}
