#include "SnippetDialog.hpp"

#include "Features/Keyboard/Snippets/Snippets.hpp"
#include "Core/AppConfig.hpp"
#include "Platform/Windowing/Controls.hpp"
#include "Platform/Str.hpp"
#include "Resources/Resource.h"

namespace {

    void _save(HWND dialog, Snippet& result) {
        Snippet snippet{.Trigger = Str::WideToUtf8(Controls::Text(GetDlgItem(dialog, IDC_SNIPPET_TRIGGER))),
                        .Text = Str::WideToUtf8(Controls::Text(GetDlgItem(dialog, IDC_SNIPPET_TEXT)))};
        if (!Snippets::Normalize(snippet)) {
            MessageBoxW(dialog,
                        L"Enter one word without spaces (up to 64 characters) and a one-line text (up to 256 characters).",
                        L"Invalid snippet", MB_OK | MB_ICONERROR);
            return;
        }
        result = std::move(snippet);
        EndDialog(dialog, IDOK);
    }

    INT_PTR CALLBACK _proc(HWND dialog, UINT message, WPARAM wParam, LPARAM lParam) {
        auto* snippet = reinterpret_cast<Snippet*>(GetWindowLongPtrW(dialog, GWLP_USERDATA));
        switch (message) {
            case WM_INITDIALOG: {
                snippet = reinterpret_cast<Snippet*>(lParam);
                SetWindowLongPtrW(dialog, GWLP_USERDATA, lParam);
                SetWindowTextW(dialog, snippet->Trigger.empty() ? L"New snippet" : L"Edit snippet");
                SetDlgItemTextW(dialog, IDC_SNIPPET_TRIGGER, Str::Utf8ToWide(snippet->Trigger).c_str());
                SetDlgItemTextW(dialog, IDC_SNIPPET_TEXT, Str::Utf8ToWide(snippet->Text).c_str());
                RECT owner, window;
                GetWindowRect(GetParent(dialog), &owner);
                GetWindowRect(dialog, &window);
                SetWindowPos(dialog, nullptr,
                             owner.left + (owner.right - owner.left - window.right + window.left) / 2,
                             owner.top + (owner.bottom - owner.top - window.bottom + window.top) / 2,
                             0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
                return TRUE;
            }
            case WM_COMMAND:
                switch (LOWORD(wParam)) {
                    case IDOK: _save(dialog, *snippet); return TRUE;
                    case IDCANCEL: EndDialog(dialog, IDCANCEL); return TRUE;
                }
                break;
        }
        return FALSE;
    }
}

bool SnippetDialog::Show(HWND owner, Snippet& snippet) {
    return DialogBoxParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(IDD_SNIPPET_EDIT), GetAncestor(owner, GA_ROOT),
                           _proc, reinterpret_cast<LPARAM>(&snippet)) == IDOK;
}
