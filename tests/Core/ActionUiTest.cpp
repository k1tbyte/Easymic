#include <cstdio>
#include <filesystem>
#include <functional>
#include <string>
#include <string_view>
#include <thread>
#include <windows.h>
#include <commctrl.h>
#include <gdiplus.h>

#include "../Check.hpp"
#include "Core/ActionLibrary.hpp"
#include "Core/Hotkeys/HotkeyCapture.hpp"
#include "Core/SettingsHost.hpp"
#include "Platform/Str.hpp"
#include "Resources/Resource.h"
#include "UI/Settings/ActionEditor.hpp"
#include "UI/Settings/ActionList.hpp"
#include "UI/Settings/ActionsPage.hpp"
#include "UI/Settings/SettingsWindow.hpp"

namespace {
    using Test::Check;

    AppConfig* _cfg = nullptr;
    std::filesystem::path _screenshots;

    HWND _child(HWND parent, const wchar_t* cls) {
        struct Search { const wchar_t* Class; HWND Found = nullptr; } search{cls};
        EnumChildWindows(parent, [](HWND hwnd, LPARAM data) -> BOOL {
            auto& search = *reinterpret_cast<Search*>(data);
            wchar_t cls[80]{};
            GetClassNameW(hwnd, cls, static_cast<int>(std::size(cls)));
            if (!wcscmp(cls, search.Class)) {
                search.Found = hwnd;
                return FALSE;
            }
            return TRUE;
        }, reinterpret_cast<LPARAM>(&search));
        return search.Found;
    }

    void _capture(HWND window, const wchar_t* name) {
        if (_screenshots.empty()) {
            return;
        }
        RedrawWindow(window, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW | RDW_ALLCHILDREN | RDW_ERASE);
        RECT rect;
        GetWindowRect(window, &rect);
        const HDC dc = GetDC(window), memory = CreateCompatibleDC(dc);
        const HBITMAP bitmap = CreateCompatibleBitmap(dc, rect.right - rect.left, rect.bottom - rect.top);
        const HGDIOBJ previous = SelectObject(memory, bitmap);
        Check(PrintWindow(window, memory, 0) != FALSE, "PrintWindow captures the private desktop window");
        SelectObject(memory, previous);
        {
            Gdiplus::Bitmap image(bitmap, nullptr);
            const CLSID png{0x557cf406, 0x1a04, 0x11d3, {0x9a, 0x73, 0x00, 0x00, 0xf8, 0x1e, 0xf3, 0x2e}};
            Check(image.Save((_screenshots / name).c_str(), &png) == Gdiplus::Ok, "save screenshot");
        }
        DeleteObject(bitmap);
        DeleteDC(memory);
        ReleaseDC(window, dc);
    }

    void _select(HWND list, const int row) {
        ListView_SetItemState(list, row, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
    }

    std::wstring _cell(HWND list, const int row, const int column) {
        wchar_t text[256]{};
        ListView_GetItemText(list, row, column, text, static_cast<int>(std::size(text)));
        return text;
    }

    void _press(HWND panel, const int id) {
        SendMessageW(panel, WM_COMMAND, MAKEWPARAM(id, BN_CLICKED), reinterpret_cast<LPARAM>(GetDlgItem(panel, id)));
    }

    void _openPage(HWND settings, const int index) {
        const HWND tree = _child(settings, WC_TREEVIEWW);
        HTREEITEM item = TreeView_GetRoot(tree);
        for (int i = 0; i < index; ++i) {
            item = TreeView_GetNextSibling(tree, item);
        }
        TreeView_SelectItem(tree, item);
    }

    bool _shown(HWND dialog, const int id) {
        const HWND control = GetDlgItem(dialog, id);
        return control && IsWindowVisible(control);
    }

    void (*_onDialog)(HWND) = nullptr;

    /// Answers an action dialog from inside its own modal loop.
    void CALLBACK _answerDialog(HWND, UINT, const UINT_PTR timer, DWORD) {
        HWND dialog = nullptr;
        EnumThreadWindows(GetCurrentThreadId(), [](HWND hwnd, LPARAM found) -> BOOL {
            if (!GetDlgItem(hwnd, IDC_ACTION_NAME)) {
                return TRUE;
            }
            *reinterpret_cast<HWND*>(found) = hwnd;
            return FALSE;
        }, reinterpret_cast<LPARAM>(&dialog));
        // Not yet shown: the next tick tries again
        if (dialog && IsWindowVisible(dialog)) {
            KillTimer(nullptr, timer);
            _onDialog(dialog);
        }
    }

    void _withDialog(void (*answer)(HWND), const std::function<void()>& open) {
        _onDialog = answer;
        SetTimer(nullptr, 0, 20, _answerDialog);
        open();
    }

    constexpr int EditButton = 203, DeleteButton = 204, DownButton = 206;

    std::wstring _text(HWND dialog, const int id) {
        wchar_t text[256]{};
        GetDlgItemTextW(dialog, id, text, static_cast<int>(std::size(text)));
        return text;
    }

    /// Collapsed rows must pull the buttons up with them, not leave them below the dialog.
    bool _buttonsInside(HWND dialog) {
        RECT client, ok;
        GetClientRect(dialog, &client);
        GetWindowRect(GetDlgItem(dialog, IDOK), &ok);
        MapWindowPoints(nullptr, dialog, reinterpret_cast<POINT*>(&ok), 2);
        return IsWindowVisible(GetDlgItem(dialog, IDOK)) && ok.bottom <= client.bottom && ok.top > 0;
    }

    void _plainAction(HWND dialog) {
        Check(_shown(dialog, IDC_ACTION_NAME) && _shown(dialog, IDC_ACTION_SOUND) && _shown(dialog, IDC_ACTION_NOTIFICATION),
              "the action's half shows name, sound and notification");
        Check(!_shown(dialog, IDC_ACTION_HOTKEY) && !_shown(dialog, IDC_ACTION_HOTKEY_LABEL) && !_shown(dialog, IDC_ACTION_APP)
                  && !_shown(dialog, IDC_ACTION_PRESSES) && !_shown(dialog, IDC_ACTION_BLOCK),
              "the action's half hides the trigger");
        Check(!_shown(dialog, IDC_ACTION_COMMAND) && !_shown(dialog, IDC_ACTION_ARGS), "a verb without arguments has neither row");
        Check(_shown(dialog, IDC_ACTION_DELETE), "an existing action can be deleted");
        Check(_buttonsInside(dialog), "the buttons follow the collapsed rows");
        _capture(dialog, L"action-plain.png");
        SetDlgItemTextW(dialog, IDC_ACTION_NAME, L"Fade");
        SendMessageW(dialog, WM_COMMAND, IDOK, 0);
    }

    void _commandAction(HWND dialog) {
        Check(_shown(dialog, IDC_ACTION_COMMAND) && !_shown(dialog, IDC_ACTION_ARGS) && _buttonsInside(dialog),
              "a command verb shows the command row");
        _capture(dialog, L"action-command.png");
        SendMessageW(dialog, WM_COMMAND, IDCANCEL, 0);
    }

    void _argsAction(HWND dialog) {
        Check(_shown(dialog, IDC_ACTION_ARGS) && !_shown(dialog, IDC_ACTION_COMMAND), "a verb with an argument shows it");
        Check(_text(dialog, IDC_ACTION_ARGS_LABEL) == L"Opacity %", "the argument carries the verb's label");
        SendMessageW(dialog, WM_COMMAND, IDCANCEL, 0);
    }

    void _trigger(HWND dialog) {
        Check(_shown(dialog, IDC_ACTION_HOTKEY) && _shown(dialog, IDC_ACTION_APP) && _shown(dialog, IDC_ACTION_PRESSES)
                  && _shown(dialog, IDC_ACTION_BLOCK),
              "the trigger's half shows the hotkey rows");
        Check(!_shown(dialog, IDC_ACTION_NAME) && !_shown(dialog, IDC_ACTION_SOUND) && !_shown(dialog, IDC_ACTION_NOTIFICATION)
                  && !_shown(dialog, IDC_ACTION_COMMAND) && !_shown(dialog, IDC_ACTION_ARGS),
              "the trigger's half hides the action");
        Check(_shown(dialog, IDC_ACTION_DELETE) && _buttonsInside(dialog), "an existing hotkey can be deleted");
        _capture(dialog, L"trigger.png");
        SetDlgItemTextW(dialog, IDC_ACTION_APP, L"Chrome.EXE");
        SendMessageW(dialog, WM_COMMAND, IDOK, 0);
    }

    void _deleteTrigger(HWND dialog) {
        SendMessageW(dialog, WM_COMMAND, IDC_ACTION_DELETE, 0);
    }

    void _registerVerbs() {
        Contexts::Kinds = {{"window", L"Window", [] { return ContextTarget{1}; }}};
        ActionRegistry::All = {
            {.Id = "mic.mute", .Title = "Toggle mute", .Group = "Microphone",
             .Make = [](const ActionContext&) -> ActionFn { return [] {}; }},
            {.Id = "launcher.run", .Title = "Command", .Group = "Launcher",
             .Flags = ActionFlags::RunsCommand | ActionFlags::NeedsArgs,
             .Make = [](const ActionContext&) -> ActionFn { return [] {}; }},
            {.Id = "window.pin", .Title = "Pin on top", .Group = "Window", .Context = "window",
             .MakeOn = [](const ActionContext&) -> TargetFn { return [](ContextTarget) { return true; }; },
             .Label = [](ContextTarget) -> std::wstring { return L"Unpin from top"; }},
            {.Id = "window.opacity", .Title = "Opacity", .Group = "Window", .ArgsLabel = "Opacity %", .ArgsHint = "10-100",
             .Context = "window",
             .MakeOn = [](const ActionContext&) -> TargetFn { return [](ContextTarget) { return true; }; },
             .Min = 10, .Max = 100, .Get = [](ContextTarget) { return 50; }, .Set = [](ContextTarget, int) { return true; }},
        };
    }

    void _run() {
        Gdiplus::GdiplusStartupInput startup;
        ULONG_PTR gdiplus = 0;
        Gdiplus::GdiplusStartup(&gdiplus, &startup, nullptr);
        const INITCOMMONCONTROLSEX controls{sizeof(controls), ICC_TAB_CLASSES | ICC_LISTVIEW_CLASSES | ICC_TREEVIEW_CLASSES};
        InitCommonControlsEx(&controls);

        _registerVerbs();
        AppConfig cfg;
        _cfg = &cfg;
        ActionLibrary::Seed(cfg);
        cfg.Actions.push_back({.Id = "launcher.run", .Name = "Open notepad", .Verb = "launcher.run", .Args = "notepad"});
        cfg.Bindings = {{.Action = "mic.mute", .Trigger = {.Keys = "F13"}}, {.Action = "gone", .Trigger = {.Keys = "F14"}}};
        Check(cfg.Actions.size() == 4, "the library holds the seeded verbs and the user's command");
        const auto creatable = [&cfg](const char* verb) { return ActionEditor::Creatable(cfg, *ActionRegistry::Find(verb)); };
        Check(!creatable("mic.mute") && !creatable("window.pin"), "a verb without arguments is not offered twice");
        Check(creatable("window.opacity") && creatable("launcher.run"), "a verb with an argument is offered again");

        ActionsPage::Register(cfg);
        static constexpr SettingsRow hotkeyRows[] = {
            {.Kind = RowKind::Custom,
             .Create = [](HWND page, const RECT& cell, int) { ActionList::Create(page, cell, *_cfg); }},
            {.Kind = RowKind::Slider, .Label = L"Multi-press window (ms)",
             .Field = Bind<&AppConfig::Core, &CoreSettings::MultiPressWindowMs>(), .Min = 100, .Max = 600, .Step = 10},
        };
        SettingsHost::AddPage({.Title = L"Hotkeys", .Rows = hotkeyRows});

        {
            SettingsWindow window(GetModuleHandleW(nullptr), nullptr, cfg);
            window.Show();
            const HWND settings = window.GetHandle();
            Check(settings != nullptr, "settings window created");
            if (!settings) {
                return;
            }

            _openPage(settings, 0);
            const HWND panel = _child(settings, L"EasyLauncher.ActionLibrary");
            const HWND tabs = _child(panel, WC_TABCONTROLW), list = _child(panel, WC_LISTVIEWW);
            Check(panel && tabs && list && TabCtrl_GetItemCount(tabs) == 2, "the Actions page has a tab per context and a global one");
            Check(ListView_GetItemCount(list) == 2 && _cell(list, 0, 0) == L"Toggle mute" && _cell(list, 1, 0) == L"Open notepad"
                      && _cell(list, 1, 1) == L"notepad",
                  "Global lists the actions without a context, with their arguments");
            Check(!(ListView_GetExtendedListViewStyle(list) & LVS_EX_CHECKBOXES), "Global has no menu ticks");
            Check(ListView_GetExtendedListViewStyle(list) & LVS_EX_GRIDLINES, "the list has grid lines like the Hotkeys one");
            _capture(settings, L"actions-global.png");

            _select(list, 1);
            _withDialog(_commandAction, [&] { _press(panel, EditButton); });
            _select(list, 0);
            _withDialog(_plainAction, [&] { _press(panel, EditButton); });
            Check(cfg.Actions[0].Name == "Fade" && _cell(list, 0, 0) == L"Fade", "Save keeps the edit and refreshes the row");

            TabCtrl_SetCurSel(tabs, 1);
            NMHDR notify{tabs, static_cast<UINT_PTR>(GetDlgCtrlID(tabs)), TCN_SELCHANGE};
            SendMessageW(panel, WM_NOTIFY, notify.idFrom, reinterpret_cast<LPARAM>(&notify));
            Check(ListView_GetItemCount(list) == 2 && _cell(list, 0, 0) == L"Pin on top" && _cell(list, 1, 0) == L"Opacity",
                  "Window lists the actions of its context");
            Check((ListView_GetExtendedListViewStyle(list) & LVS_EX_CHECKBOXES) && ListView_GetCheckState(list, 0)
                      && ListView_GetCheckState(list, 1),
                  "Window ticks follow InMenu");
            _capture(settings, L"actions-window.png");

            ListView_SetCheckState(list, 0, FALSE);
            Check(!cfg.Actions[1].InMenu && cfg.Actions[2].InMenu, "unticking a row clears its InMenu");

            _select(list, 0);
            _press(panel, DownButton);
            Check(cfg.Actions[1].Verb == "window.opacity" && cfg.Actions[2].Verb == "window.pin"
                      && _cell(list, 0, 0) == L"Opacity" && ListView_GetNextItem(list, -1, LVNI_SELECTED) == 1,
                  "Move down swaps neighbours in the library and follows the row");
            _withDialog(_argsAction, [&] { _select(list, 0); _press(panel, EditButton); });

            _select(list, 1);
            _press(panel, DeleteButton);
            Check(ListView_GetItemCount(list) == 1 && cfg.Actions.size() == 3, "Delete drops an action nothing uses");
            Check(creatable("window.pin"), "a verb whose action is gone can be added again");

            _openPage(settings, 1);
            const HWND hotkeys = _child(settings, WC_LISTVIEWW);
            Check(ListView_GetItemCount(hotkeys) == 3, "the Hotkeys page lists the bindings and the add row");
            Check(_cell(hotkeys, 0, 0) == L"Fade" && _cell(hotkeys, 0, 1) == L"F13" && _cell(hotkeys, 1, 0) == L"? gone",
                  "a binding shows its action's name, and a missing action stays visible");
            _capture(settings, L"hotkeys.png");

            const HWND slider = _child(settings, TRACKBAR_CLASSW);
            const HWND hotkeyPage = GetParent(hotkeys);
            RECT listBox, sliderBox, client, unit{0, 0, 0, 10};
            GetWindowRect(hotkeys, &listBox);
            GetWindowRect(slider, &sliderBox);
            GetClientRect(hotkeyPage, &client);
            MapWindowPoints(nullptr, hotkeyPage, reinterpret_cast<POINT*>(&listBox), 2);
            MapWindowPoints(nullptr, hotkeyPage, reinterpret_cast<POINT*>(&sliderBox), 2);
            MapDialogRect(hotkeyPage, &unit);
            Check(listBox.bottom <= sliderBox.top && sliderBox.top - listBox.bottom <= unit.bottom,
                  "the list runs down to the slider");
            Check(client.bottom - sliderBox.bottom <= unit.bottom, "the slider sits at the bottom of the page");

            const HWND page = GetParent(hotkeys);
            NMITEMACTIVATE activate{};
            activate.hdr = {hotkeys, static_cast<UINT_PTR>(GetDlgCtrlID(hotkeys)), NM_DBLCLK};
            activate.iItem = 0;
            _withDialog(_trigger, [&] { SendMessageW(page, WM_NOTIFY, activate.hdr.idFrom, reinterpret_cast<LPARAM>(&activate)); });
            Check(cfg.Bindings[0].Trigger.App == "chrome.exe", "Save keeps the trigger's app, canonical");
            Check(cfg.Bindings[0].Action == "mic.mute", "editing a trigger leaves its action alone");

            activate.iItem = 1;
            _withDialog(_deleteTrigger, [&] { SendMessageW(page, WM_NOTIFY, activate.hdr.idFrom, reinterpret_cast<LPARAM>(&activate)); });
            Check(cfg.Bindings.size() == 1 && ListView_GetItemCount(hotkeys) == 2, "Delete in the trigger dialog drops the binding only");
            Check(ActionLibrary::Find(cfg, "mic.mute") != nullptr, "the action stays in the library");

            SendMessageW(settings, WM_COMMAND, IDCANCEL, 0);
        }
        SettingsHost::Pages.clear();
        Gdiplus::GdiplusShutdown(gdiplus);
    }
}

void AppConfig::Save() const {}
namespace SettingsPages { void Open() {} void Close() {} }
namespace UAC { bool IsElevated() { return false; } }

namespace HotkeyCapture {
    bool IsActive() { return false; }
    uint64_t CapturedMask() { return 0; }
    bool Start(HWND, DoneCallback, Options) { return false; }
    void Finish() {}
    void Cancel() {}
}

int main(int argc, char** argv) {
    if (argc == 2 && std::string_view(argv[1]) == "--screenshots") {
        _screenshots = std::filesystem::temp_directory_path()
                       / (L"easylauncher-action-ui-" + std::to_wstring(GetCurrentProcessId()));
        std::filesystem::create_directory(_screenshots);
    }
    const std::wstring name = L"EasyLauncher.ActionUiTest." + std::to_wstring(GetCurrentProcessId());
    const HDESK desktop = CreateDesktopW(name.c_str(), nullptr, nullptr, 0,
                                         DESKTOP_CREATEWINDOW | DESKTOP_READOBJECTS | DESKTOP_WRITEOBJECTS, nullptr);
    if (!desktop) {
        std::printf("Cannot create private test desktop: %lu\n", GetLastError());
        return 1;
    }
    std::thread test([desktop] {
        if (!SetThreadDesktop(desktop)) {
            Check(false, "attach test thread to its private desktop");
            return;
        }
        _run();
    });
    test.join();
    CloseDesktop(desktop);
    if (!_screenshots.empty()) {
        std::printf("Screenshots: %s\n", Str::WideToUtf8(_screenshots.wstring()).c_str());
    }
    if (Test::Failures) {
        return 1;
    }
    std::puts("action UI checks passed (private desktop, no input injection)");
}
