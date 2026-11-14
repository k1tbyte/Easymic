#pragma once

#include <windows.h>

struct Snippet;

namespace SnippetDialog {
    bool Show(HWND owner, Snippet& snippet);
}
