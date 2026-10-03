#include "ActionList.hpp"

#include <algorithm>
#include <commctrl.h>
#include <string>
#include <vector>

#include "ActionDialog.hpp"
#include "ActionEditor.hpp"
#include "Core/ActionLibrary.hpp"
#include "Core/Hotkeys/KeyNames.hpp"
#include "Platform/Windowing/Controls.hpp"
#include "Platform/Windowing/Foreground.hpp"
#include "Resources/Resource.h"
#include "Str.hpp"

namespace {

    /// Verb ids start here in the add menu; entries use their index + 1.
    constexpr UINT FirstVerbItem = 1000;

    /// A tint of the list's own background, not a fixed colour: pulling red and blue down leaves a green cast on any base.
    COLORREF _commandRowColor() {
        const COLORREF background = GetSysColor(COLOR_WINDOW);
        return RGB(GetRValue(background) * 93 / 100, GetGValue(background),
                   GetBValue(background) * 93 / 100);
    }

    bool _runsCommand(const ActionDesc* desc) {
        return desc && HasFlag(desc->Flags, ActionFlags::RunsCommand);
    }

    std::string _describe(const HotkeyTrigger& trigger) {
        std::string hotkey = trigger.Keys;
        if (hotkey.empty()) {
            return hotkey;
        }

        if (!trigger.App.empty()) {
            hotkey += " [" + trigger.App + "]";
        }
        if (trigger.Presses > 1) {
            hotkey += " x" + std::to_string(trigger.Presses);
        }
        if (trigger.OnRelease) {
            hotkey += " (release)";
        }
        return hotkey;
    }

    void _addRow(HWND list, const std::string& name, const std::string& hotkey, const std::string& command,
                 const bool runsCommand) {
        const std::wstring cells[] = {Str::Utf8ToWide(name), Str::Utf8ToWide(hotkey), Str::Utf8ToWide(command)};

        LVITEMW item{};
        item.mask = LVIF_TEXT | LVIF_PARAM;
        item.iItem = static_cast<int>(SendMessageW(list, LVM_GETITEMCOUNT, 0, 0));
        item.lParam = runsCommand; // the custom draw reads it back
        item.pszText = const_cast<LPWSTR>(cells[0].c_str());
        const int index = static_cast<int>(SendMessageW(list, LVM_INSERTITEMW, 0, (LPARAM)&item));

        for (int column = 1; column < static_cast<int>(std::size(cells)); column++) {
            item.iSubItem = column;
            item.pszText = const_cast<LPWSTR>(cells[column].c_str());
            SendMessageW(list, LVM_SETITEMTEXTW, index, (LPARAM)&item);
        }
    }

    void _fill(HWND list, const AppConfig& cfg) {
        SendMessageW(list, LVM_DELETEALLITEMS, 0, 0);

        for (const Binding& binding : cfg.Bindings) {
            const ActionEntry* const entry = ActionLibrary::Find(cfg, binding.Action);
            // An action that is gone stays visible by its id: the row can be fixed or deleted, not silently lost
            _addRow(list, entry ? entry->Name : "? " + binding.Action, _describe(binding.Trigger),
                    entry ? entry->Args : "", entry && _runsCommand(ActionRegistry::Find(entry->Verb)));
        }
        _addRow(list, "+ Add hotkey...", "", "", false);

        Controls::FitColumns(list, {32, 38});
    }

    /// Unique is the combination with its press count and app. Names compare safely: every stored one is KeyNames::Format's.
    void _clearHotkey(AppConfig& cfg, const HotkeyTrigger& wanted, const int exceptIndex) {
        if (wanted.Keys.empty()) {
            return;
        }

        for (int i = 0; i < static_cast<int>(cfg.Bindings.size()); i++) {
            HotkeyTrigger& trigger = cfg.Bindings[i].Trigger;
            if (i != exceptIndex && trigger.Keys == wanted.Keys && trigger.Presses == wanted.Presses
                && trigger.App == wanted.App) {
                trigger.Keys.clear();
            }
        }
    }

    /// An index past the end is a new binding that points at `seed.Action`.
    void _edit(HWND owner, AppConfig& cfg, const int index, const Binding& seed) {
        const bool isExisting = index < static_cast<int>(cfg.Bindings.size());
        Binding binding = isExisting ? cfg.Bindings[index] : seed;
        const ActionEntry* const entry = ActionLibrary::Find(cfg, binding.Action);
        const ActionDesc* const desc = entry ? ActionRegistry::Find(entry->Verb) : nullptr;

        const ActionLayout layout{
            .Title = entry ? entry->Name : "Hotkey",
            .HoldOnly = desc && desc->MakeRelease != nullptr,
            .AllowDelete = isExisting,
        };

        if (!KeyNames::Parse(binding.Trigger.Keys)) {
            binding.Trigger.Keys.clear();
        }

        switch (ActionDialog::EditTrigger(GetModuleHandleW(nullptr), owner, binding.Trigger, layout)) {
            case ActionDialog::Result::Cancel:
                return;
            case ActionDialog::Result::Delete:
                cfg.Bindings.erase(cfg.Bindings.begin() + index);
                return;
            case ActionDialog::Result::Save:
                break;
        }

        binding.Trigger.App = Foreground::CanonicalApp(binding.Trigger.App);
        _clearHotkey(cfg, binding.Trigger, isExisting ? index : -1);

        if (isExisting) {
            cfg.Bindings[index] = std::move(binding);
        } else {
            cfg.Bindings.push_back(std::move(binding));
        }
    }

    /// Context order, the global ones first.
    int _contextRank(const ActionEntry& entry) {
        const ActionDesc* const desc = ActionRegistry::Find(entry.Verb);
        const auto kind = desc ? std::ranges::find(Contexts::Kinds, desc->Context, &ContextKind::Id) : Contexts::Kinds.end();
        return desc && desc->Context.empty() ? 0 : static_cast<int>(kind - Contexts::Kinds.begin()) + 1;
    }

    /// The library's actions by context, then "New action" with every verb.
    void _add(HWND owner, AppConfig& cfg) {
        std::vector<const ActionEntry*> entries;
        for (const ActionEntry& entry : cfg.Actions) {
            if (ActionRegistry::Find(entry.Verb)) {
                entries.push_back(&entry);
            }
        }
        std::ranges::stable_sort(entries, {}, [](const ActionEntry* entry) { return _contextRank(*entry); });

        HMENU menu = CreatePopupMenu();
        for (size_t i = 0; i < entries.size(); i++) {
            if (i && _contextRank(*entries[i]) != _contextRank(*entries[i - 1])) {
                AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
            }
            AppendMenuW(menu, MF_STRING, i + 1, Str::Utf8ToWide(entries[i]->Name).c_str());
        }

        HMENU verbs = CreatePopupMenu();
        for (size_t i = 0; i < ActionRegistry::All.size(); i++) {
            if (ActionEditor::Creatable(cfg, ActionRegistry::All[i])) {
                AppendMenuW(verbs, MF_STRING, FirstVerbItem + i,
                            Str::Utf8ToWide(std::string{ActionRegistry::All[i].Title}).c_str());
            }
        }
        if (!entries.empty()) {
            AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
        }
        AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(verbs), L"New action");

        POINT cursor;
        GetCursorPos(&cursor);
        const UINT chosen = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY, cursor.x, cursor.y, 0, owner, nullptr);
        DestroyMenu(menu);

        std::string action;
        if (chosen >= FirstVerbItem) {
            action = ActionEditor::Create(owner, cfg, ActionRegistry::All[chosen - FirstVerbItem]);
        } else if (chosen) {
            action = entries[chosen - 1]->Id;
        }
        if (!action.empty()) {
            _edit(owner, cfg, static_cast<int>(cfg.Bindings.size()), {.Action = std::move(action)});
        }
    }

    /// The list notifies its parent, which is the grid's page: so the page is subclassed while it lives.
    LRESULT CALLBACK _pageProc(HWND page, UINT message, WPARAM wParam, LPARAM lParam, UINT_PTR id, DWORD_PTR data) {
        if (message == WM_NCDESTROY) {
            RemoveWindowSubclass(page, _pageProc, id);
        } else if (message == WM_NOTIFY && reinterpret_cast<const NMHDR*>(lParam)->idFrom == IDC_HOTKEYS_LIST) {
            const auto* header = reinterpret_cast<const NMHDR*>(lParam);
            auto& cfg = *reinterpret_cast<AppConfig*>(data);

            if (header->code == NM_DBLCLK) {
                const HWND list = header->hwndFrom;
                const int row = reinterpret_cast<const NMITEMACTIVATE*>(lParam)->iItem;
                if (row != -1) {
                    const HWND owner = GetAncestor(page, GA_ROOT);
                    row < static_cast<int>(cfg.Bindings.size()) ? _edit(owner, cfg, row, {}) : _add(owner, cfg);
                    _fill(list, cfg);
                }
                return 0;
            }

            if (header->code == NM_CUSTOMDRAW) {
                auto* draw = reinterpret_cast<NMLVCUSTOMDRAW*>(lParam);
                if (draw->nmcd.dwDrawStage == CDDS_PREPAINT) {
                    return CDRF_NOTIFYITEMDRAW;
                }
                if (draw->nmcd.dwDrawStage == CDDS_ITEMPREPAINT && draw->nmcd.lItemlParam) {
                    draw->clrTextBk = _commandRowColor();
                }
                return CDRF_DODEFAULT;
            }
        }

        return DefSubclassProc(page, message, wParam, lParam);
    }

} // anonymous namespace

void ActionList::Create(HWND page, const RECT& cell, AppConfig& cfg) {
    const HWND list = Controls::Create(page, page, WC_LISTVIEWW, L"",
                                       LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS | WS_TABSTOP,
                                       cell, IDC_HOTKEYS_LIST, WS_EX_CLIENTEDGE);
    SendMessageW(list, LVM_SETEXTENDEDLISTVIEWSTYLE, 0, LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES | LVS_EX_LABELTIP);

    const wchar_t* titles[] = {L"Action", L"Hotkey", L"Arguments"};
    LVCOLUMNW column{.mask = LVCF_TEXT | LVCF_SUBITEM};
    for (int i = 0; i < static_cast<int>(std::size(titles)); i++) {
        column.iSubItem = i;
        column.pszText = const_cast<wchar_t*>(titles[i]);
        SendMessageW(list, LVM_INSERTCOLUMNW, i, (LPARAM)&column);
    }

    SetWindowSubclass(page, _pageProc, 0, reinterpret_cast<DWORD_PTR>(&cfg));
    _fill(list, cfg);
}
