#include "RemapPage.hpp"

#include <windows.h>

#include <algorithm>
#include <commctrl.h>
#include <string>
#include <vector>

#include "Core/AppConfig.hpp"
#include "Core/SettingsHost.hpp"
#include "Platform/Str.hpp"
#include "Platform/Windowing/Controls.hpp"
#include "Platform/Windowing/Foreground.hpp"
#include "RemapDialog.hpp"

namespace {

    enum : int { IdList = 300, IdAdd, IdEdit, IdRemove };
    constexpr wchar_t PanelClass[] = L"EasyLauncher.KeyRemap";

    AppConfig* _config = nullptr;

    std::vector<KeyRemap>& _rules() { return _config->Remap.Rules; }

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
        for (int i = 0; i < static_cast<int>(_rules().size()); ++i) {
            const KeyRemap& rule = _rules()[i];
            const std::wstring cells[] = {Str::Utf8ToWide(rule.From), Str::Utf8ToWide(rule.To),
                                          rule.App.empty() ? L"Every app" : Str::Utf8ToWide(rule.App)};
            LVITEMW item{.mask = LVIF_TEXT, .iItem = i, .pszText = const_cast<wchar_t*>(cells[0].c_str())};
            ListView_InsertItem(list, &item);
            ListView_SetItemText(list, i, 1, const_cast<wchar_t*>(cells[1].c_str()));
            ListView_SetItemText(list, i, 2, const_cast<wchar_t*>(cells[2].c_str()));
        }
        Controls::FitColumns(list, {30, 30});
        if (select >= 0) {
            Controls::Select(list, select);
        }
        _syncButtons(panel);
    }

    void _edit(HWND panel, const int row) {
        const bool existing = row >= 0 && row < static_cast<int>(_rules().size());
        KeyRemap rule = existing ? _rules()[row] : KeyRemap{};
        if (!RemapDialog::Show(panel, rule, _config->Bindings)) {
            return;
        }
        rule.App = Foreground::CanonicalApp(rule.App);

        // A second rule for one key and app would never fire: the edited one replaces it
        std::vector<KeyRemap> next;
        int select = -1;
        for (int i = 0; i < static_cast<int>(_rules().size()); ++i) {
            if (i == row) {
                select = static_cast<int>(next.size());
                next.push_back(rule);
            } else if (_rules()[i].From != rule.From || _rules()[i].App != rule.App) {
                next.push_back(_rules()[i]);
            }
        }
        if (!existing) {
            select = static_cast<int>(next.size());
            next.push_back(rule);
        }
        _rules() = std::move(next);
        _fill(panel, select);
    }

    void _remove(HWND panel) {
        const int row = _selected(panel);
        if (row >= 0 && row < static_cast<int>(_rules().size())) {
            _rules().erase(_rules().begin() + row);
            _fill(panel, std::min(row, static_cast<int>(_rules().size()) - 1));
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

    void _create(HWND page, const RECT& cell, const int id) {
        const HWND panel = Controls::Panel(page, cell, id, PanelClass, _proc);
        if (!panel) {
            return;
        }

        const int width = cell.right - cell.left, height = cell.bottom - cell.top;
        const auto add = [&](const wchar_t* cls, const wchar_t* text, const DWORD style, const RECT& at,
                             const int childId) {
            return Controls::Create(page, panel, cls, text, style, at, childId);
        };

        add(WC_STATICW, L"Keys and mouse buttons sent as others; a rule for an app wins over every app's", SS_LEFT,
            {0, 0, width, 8}, -1);
        Controls::List(page, panel, {0, 11, width, height - 18}, IdList, {L"Keys", L"Sends", L"App"}, 0,
                       LVS_EX_GRIDLINES | LVS_EX_LABELTIP);
        add(WC_BUTTONW, L"Add...", BS_PUSHBUTTON | WS_TABSTOP, {0, height - 14, 50, height}, IdAdd);
        add(WC_BUTTONW, L"Edit...", BS_PUSHBUTTON | WS_TABSTOP, {54, height - 14, 104, height}, IdEdit);
        add(WC_BUTTONW, L"Remove", BS_PUSHBUTTON | WS_TABSTOP, {108, height - 14, 158, height}, IdRemove);
        _fill(panel);
    }

    constexpr SettingsRow Rows[] = {
        {.Kind = RowKind::Custom, .Create = &_create},
    };

} // anonymous namespace

namespace RemapPage {

    void Register(AppConfig& config) {
        _config = &config;
        SettingsHost::AddPage({.Title = L"Remap", .Rows = Rows, .Parent = SettingsHost::HotkeysPage});
    }
}
