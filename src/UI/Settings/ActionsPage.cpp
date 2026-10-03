#include "ActionsPage.hpp"

#include <algorithm>
#include <string>
#include <utility>
#include <vector>
#include <windows.h>
#include <commctrl.h>

#include "ActionEditor.hpp"
#include "Core/ActionRegistry.hpp"
#include "Core/Contexts.hpp"
#include "Core/SettingsHost.hpp"
#include "Platform/Windowing/Controls.hpp"
#include "Str.hpp"

namespace {

    enum : int { IdTabs = 200, IdList, IdAdd, IdEdit, IdDelete, IdUp, IdDown };
    constexpr wchar_t PanelClass[] = L"EasyLauncher.ActionLibrary";

    AppConfig* _config = nullptr;
    /// Tab 0 is the actions with no context, then one per registered context.
    int _tab = 0;
    /// The list's rows, top to bottom: indices into the config's actions.
    std::vector<size_t> _shown;
    /// A row inserted with its box ticked reports a change of state like a click does.
    bool _filling = false;

    HWND _list(const HWND panel) {
        return GetDlgItem(panel, IdList);
    }

    std::string_view _context() {
        return _tab == 0 ? std::string_view{} : Contexts::Kinds[_tab - 1].Id;
    }

    /// A verb nobody registered has no context to tell: it sits with the global ones, where it can be deleted.
    bool _belongs(const ActionEntry& entry) {
        const ActionDesc* const desc = ActionRegistry::Find(entry.Verb);
        return (desc ? desc->Context : std::string_view{}) == _context();
    }

    int _selected(const HWND panel) {
        return ListView_GetNextItem(_list(panel), -1, LVNI_SELECTED);
    }

    ActionEntry* _entryAt(const int row) {
        return row >= 0 && row < static_cast<int>(_shown.size()) ? &_config->Actions[_shown[row]] : nullptr;
    }

    void _syncButtons(const HWND panel) {
        const int row = _selected(panel);
        const bool has = _entryAt(row) != nullptr;
        EnableWindow(GetDlgItem(panel, IdEdit), has);
        EnableWindow(GetDlgItem(panel, IdDelete), has);
        EnableWindow(GetDlgItem(panel, IdUp), has && row > 0);
        EnableWindow(GetDlgItem(panel, IdDown), has && row + 1 < static_cast<int>(_shown.size()));
    }

    void _fill(const HWND panel, const int select = -1) {
        const HWND list = _list(panel);
        const bool inMenu = _tab != 0;
        _filling = true;
        ListView_DeleteAllItems(list);
        ListView_SetExtendedListViewStyleEx(list, LVS_EX_CHECKBOXES, inMenu ? LVS_EX_CHECKBOXES : 0);

        _shown.clear();
        for (size_t i = 0; i < _config->Actions.size(); ++i) {
            if (_belongs(_config->Actions[i])) {
                _shown.push_back(i);
            }
        }
        for (int row = 0; row < static_cast<int>(_shown.size()); ++row) {
            const ActionEntry& entry = _config->Actions[_shown[row]];
            const std::wstring name = Str::Utf8ToWide(entry.Name), args = Str::Utf8ToWide(entry.Args);
            LVITEMW item{.mask = LVIF_TEXT, .iItem = row, .pszText = const_cast<wchar_t*>(name.c_str())};
            ListView_InsertItem(list, &item);
            ListView_SetItemText(list, row, 1, const_cast<wchar_t*>(args.c_str()));
            if (inMenu) {
                ListView_SetCheckState(list, row, entry.InMenu);
            }
        }
        _filling = false;

        Controls::FitColumns(list, {45});
        if (select >= 0 && select < static_cast<int>(_shown.size())) {
            ListView_SetItemState(list, select, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
        }
        _syncButtons(panel);
    }

    void _add(const HWND panel) {
        const std::string_view context = _context();
        const ActionDesc* const verb = ActionEditor::PickVerb(GetAncestor(panel, GA_ROOT), [context](const ActionDesc& desc) {
            return desc.Context == context && ActionEditor::Creatable(*_config, desc);
        });
        if (verb && !ActionEditor::Create(GetAncestor(panel, GA_ROOT), *_config, *verb).empty()) {
            _fill(panel);
            const int last = static_cast<int>(_shown.size()) - 1;
            ListView_SetItemState(_list(panel), last, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
        }
    }

    void _remove(const HWND panel, const ActionEntry& entry) {
        if (ActionEditor::IsUsed(*_config, entry.Id)
            && MessageBoxW(GetAncestor(panel, GA_ROOT), L"Hotkeys that use this action are removed too. Delete it?",
                           L"Delete action", MB_YESNO | MB_ICONQUESTION) != IDYES) {
            return;
        }
        ActionEditor::Remove(*_config, std::string(entry.Id));
    }

    void _edit(const HWND panel) {
        const int row = _selected(panel);
        ActionEntry* const entry = _entryAt(row);
        if (!entry) {
            return;
        }
        switch (ActionEditor::Edit(GetAncestor(panel, GA_ROOT), *_config, *entry, true)) {
            case ActionDialog::Result::Delete:
                _remove(panel, *entry);
                _fill(panel, row);
                break;
            case ActionDialog::Result::Save:
                _fill(panel, row);
                break;
            case ActionDialog::Result::Cancel:
                break;
        }
    }

    void _delete(const HWND panel) {
        const int row = _selected(panel);
        if (const ActionEntry* const entry = _entryAt(row)) {
            _remove(panel, *entry);
            _fill(panel, row);
        }
    }

    /// Neighbours in the tab swap places in the library: that is the menu's order for the context.
    void _move(const HWND panel, const int step) {
        const int row = _selected(panel);
        const int to = row + step;
        if (!_entryAt(row) || !_entryAt(to)) {
            return;
        }
        std::swap(_config->Actions[_shown[row]], _config->Actions[_shown[to]]);
        _fill(panel, to);
    }

    void _toggled(const int row) {
        if (ActionEntry* const entry = _entryAt(row)) {
            entry->InMenu = !entry->InMenu;
        }
    }

    LRESULT CALLBACK _proc(const HWND panel, const UINT message, const WPARAM wParam, const LPARAM lParam) {
        if (message == WM_COMMAND && HIWORD(wParam) == BN_CLICKED) {
            switch (LOWORD(wParam)) {
                case IdAdd:    _add(panel); return 0;
                case IdEdit:   _edit(panel); return 0;
                case IdDelete: _delete(panel); return 0;
                case IdUp:     _move(panel, -1); return 0;
                case IdDown:   _move(panel, 1); return 0;
            }
        }
        if (message != WM_NOTIFY) {
            return DefWindowProcW(panel, message, wParam, lParam);
        }

        const auto* header = reinterpret_cast<const NMHDR*>(lParam);
        if (header->idFrom == IdTabs && header->code == TCN_SELCHANGE) {
            _tab = TabCtrl_GetCurSel(header->hwndFrom);
            _fill(panel);
        } else if (header->idFrom == IdList && header->code == NM_DBLCLK) {
            _edit(panel);
        } else if (header->idFrom == IdList && header->code == LVN_ITEMCHANGED && !_filling) {
            const auto* change = reinterpret_cast<const NMLISTVIEW*>(lParam);
            if ((change->uChanged & LVIF_STATE) && ((change->uNewState ^ change->uOldState) & LVIS_STATEIMAGEMASK)) {
                _toggled(change->iItem);
            }
            _syncButtons(panel);
        }
        return 0;
    }

    void _create(const HWND page, const RECT& cell, const int id) {
        const HWND panel = Controls::Panel(page, cell, id, PanelClass, _proc);
        if (!panel) {
            return;
        }

        const int width = cell.right - cell.left, height = cell.bottom - cell.top;
        _tab = 0;
        const HWND tabs = Controls::Create(page, panel, WC_TABCONTROLW, L"", WS_TABSTOP | WS_CLIPSIBLINGS,
                                           {0, 0, width, 14}, IdTabs);
        TCITEMW tab{.mask = TCIF_TEXT, .pszText = const_cast<wchar_t*>(L"Global")};
        TabCtrl_InsertItem(tabs, 0, &tab);
        for (const ContextKind& kind : Contexts::Kinds) {
            tab.pszText = const_cast<wchar_t*>(kind.Title);
            TabCtrl_InsertItem(tabs, TabCtrl_GetItemCount(tabs), &tab);
        }

        const HWND list = Controls::Create(page, panel, WC_LISTVIEWW, L"",
                                           LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS | WS_TABSTOP,
                                           {0, 16, width, height - 18}, IdList, WS_EX_CLIENTEDGE);
        ListView_SetExtendedListViewStyle(list, LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES | LVS_EX_LABELTIP);
        LVCOLUMNW column{.mask = LVCF_TEXT, .pszText = const_cast<wchar_t*>(L"Action")};
        ListView_InsertColumn(list, 0, &column);
        column.pszText = const_cast<wchar_t*>(L"Arguments");
        ListView_InsertColumn(list, 1, &column);

        const struct { const wchar_t* Text; int Id; } buttons[] = {
            {L"Add...", IdAdd}, {L"Edit...", IdEdit}, {L"Delete", IdDelete}, {L"Move up", IdUp}, {L"Move down", IdDown}};
        int left = 0;
        for (const auto& [text, buttonId] : buttons) {
            Controls::Create(page, panel, WC_BUTTONW, text, BS_PUSHBUTTON | WS_TABSTOP,
                             {left, height - 14, left + 50, height}, buttonId);
            left += 54;
        }
        _fill(panel);
    }

    constexpr SettingsRow Rows[] = {
        {.Kind = RowKind::Text,
         .Label = L"Hotkeys and the actions menu run these (a verb with its arguments):"},
        {.Kind = RowKind::Custom, .Create = _create},
    };

} // anonymous namespace

void ActionsPage::Register(AppConfig& config) {
    _config = &config;
    SettingsHost::AddPage({.Title = L"Actions", .Rows = Rows});
}
