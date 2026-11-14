#include "SnippetsPage.hpp"

#include <algorithm>
#include <commctrl.h>
#include <string>
#include <vector>

#include "Features/Keyboard/Snippets/Snippets.hpp"
#include "Core/AppConfig.hpp"
#include "Platform/Windowing/Controls.hpp"
#include "Platform/Str.hpp"
#include "SnippetDialog.hpp"

namespace {

    enum : int { IdList = 300, IdAdd, IdEdit, IdRemove };
    constexpr wchar_t PanelClass[] = L"EasyLauncher.KeyboardSnippets";

    AppConfig* _config = nullptr;

    std::vector<Snippet>& _snippets() { return _config->Keyboard.Snippets; }

    int _selected(HWND panel) {
        return Controls::Selected(GetDlgItem(panel, IdList));
    }

    void _syncButtons(HWND panel) {
        const BOOL selected = _selected(panel) >= 0;
        EnableWindow(GetDlgItem(panel, IdEdit), selected);
        EnableWindow(GetDlgItem(panel, IdRemove), selected);
    }

    void _fill(HWND panel, const int select = -1) {
        const HWND list = GetDlgItem(panel, IdList);
        ListView_DeleteAllItems(list);
        for (int i = 0; i < static_cast<int>(_snippets().size()); ++i) {
            const Snippet& snippet = _snippets()[i];
            std::wstring trigger = Str::Utf8ToWide(snippet.Trigger);
            LVITEMW item{.mask = LVIF_TEXT, .iItem = i, .pszText = trigger.data()};
            ListView_InsertItem(list, &item);
            std::wstring text = Str::Utf8ToWide(snippet.Text);
            ListView_SetItemText(list, i, 1, text.data());
        }
        Controls::FitColumns(list, {35});
        if (select >= 0) {
            Controls::Select(list, select);
        }
        _syncButtons(panel);
    }

    void _edit(HWND panel, const int row) {
        const bool existing = row >= 0 && row < static_cast<int>(_snippets().size());
        Snippet snippet = existing ? _snippets()[row] : Snippet{};
        if (!SnippetDialog::Show(panel, snippet) || !Snippets::Put(_snippets(), snippet,
                                                                   existing ? row : static_cast<size_t>(-1))) {
            return;
        }
        const auto it = std::ranges::find(_snippets(), snippet);
        _fill(panel, static_cast<int>(it - _snippets().begin()));
    }

    void _remove(HWND panel) {
        const int row = _selected(panel);
        if (row >= 0 && row < static_cast<int>(_snippets().size())) {
            _snippets().erase(_snippets().begin() + row);
            _fill(panel, std::min(row, static_cast<int>(_snippets().size()) - 1));
        }
    }

    LRESULT CALLBACK _proc(HWND panel, const UINT message, const WPARAM wParam, const LPARAM lParam) {
        switch (message) {
            case WM_COMMAND:
                if (HIWORD(wParam) == BN_CLICKED) {
                    switch (LOWORD(wParam)) {
                        case IdAdd: _edit(panel, -1); break;
                        case IdEdit: _edit(panel, _selected(panel)); break;
                        case IdRemove: _remove(panel); break;
                        default: break;
                    }
                }
                return 0;
            case WM_NOTIFY:
                if (const auto* header = reinterpret_cast<const NMHDR*>(lParam); header->idFrom == IdList) {
                    if (header->code == NM_DBLCLK) {
                        _edit(panel, _selected(panel));
                    } else if (header->code == LVN_ITEMCHANGED) {
                        _syncButtons(panel);
                    }
                }
                return 0;
            default:
                return DefWindowProcW(panel, message, wParam, lParam);
        }
    }
}

void SnippetsPage::Create(HWND page, const RECT& cell, const int id, AppConfig& config) {
    const HWND panel = Controls::Panel(page, cell, id, PanelClass, _proc);
    if (!panel) {
        return;
    }

    _config = &config;
    const int width = cell.right - cell.left, height = cell.bottom - cell.top;
    const auto add = [&](const wchar_t* cls, const wchar_t* text, const DWORD style, const RECT& at, const int childId,
                         const DWORD exStyle = 0) {
        return Controls::Create(page, panel, cls, text, style, at, childId, exStyle);
    };

    add(WC_STATICW, L"Type the trigger, then the expand key: the word becomes the text", SS_LEFT, {0, 0, width, 8}, -1);
    Controls::List(page, panel, {0, 11, width, height - 18}, IdList, {L"Trigger", L"Text"},
                   LVS_NOSORTHEADER);
    add(WC_BUTTONW, L"Add...", BS_PUSHBUTTON | WS_TABSTOP, {0, height - 14, 50, height}, IdAdd);
    add(WC_BUTTONW, L"Edit...", BS_PUSHBUTTON | WS_TABSTOP, {54, height - 14, 104, height}, IdEdit);
    add(WC_BUTTONW, L"Remove", BS_PUSHBUTTON | WS_TABSTOP, {108, height - 14, 158, height}, IdRemove);
    _fill(panel);
}
