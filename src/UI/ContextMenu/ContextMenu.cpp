#include "ContextMenu.hpp"

#include <atomic>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "SliderPopup.hpp"
#include "Core/ActionLibrary.hpp"
#include "Core/AppConfig.hpp"
#include "Core/Dispatcher.hpp"
#include "Core/Feedback.hpp"
#include "Platform/Str.hpp"

namespace {

    using Items = std::vector<ActionLibrary::MenuItem>;

    const AppConfig* _config = nullptr;
    Feedback* _feedback = nullptr;
    HINSTANCE _instance = nullptr;
    HWND _owner = nullptr;
    bool _open = false;

    /// A menu dismisses on an outside click only when its owner is the foreground window. Hidden: no taskbar button.
    HWND _ownerWindow() {
        if (!_owner) {
            _owner = CreateWindowExW(WS_EX_TOOLWINDOW, L"STATIC", L"", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr,
                                     _instance, nullptr);
        }
        return _owner;
    }

    /// A low-level hook is not input as far as the foreground lock goes. Sharing the foreground thread's input
    /// queue for the one call lifts it; a hung thread is left alone, since its queue would stall ours.
    void _takeForeground(const HWND window) {
        const HWND foreground = GetForegroundWindow();
        const DWORD owner = foreground && !IsHungAppWindow(foreground)
                                ? GetWindowThreadProcessId(foreground, nullptr) : 0;
        const DWORD self = GetCurrentThreadId();
        const bool attached = owner && owner != self && AttachThreadInput(self, owner, TRUE);
        SetForegroundWindow(window);
        if (attached) {
            AttachThreadInput(self, owner, FALSE);
        }
    }

    /// Action worker.
    void _fail(const std::string& name) {
        _feedback->Post(name + " failed");
    }

    /// Latest wins: a drag moves far more often than the worker needs to hear.
    struct Slide {
        std::atomic<int> Value{0};
        std::atomic<bool> Queued{false};
        std::atomic<bool> Told{false};
    };

    /// UI thread. A failure is told once, not on every move.
    void _slide(const ActionLibrary::MenuItem& item, const POINT at) {
        const ActionDesc* const verb = item.Slider;
        const auto slide = std::make_shared<Slide>();
        SliderPopup::Run(at, Str::Utf8ToWide(item.Name).c_str(), verb->Min, verb->Max, verb->Get(item.Target),
                         [slide, verb, target = item.Target, name = item.Name](const int value) {
                             slide->Value = value;
                             if (slide->Queued.exchange(true)) {
                                 return;
                             }
                             Dispatcher::Post([slide, verb, target, name] {
                                 slide->Queued = false;
                                 if (!verb->Set(target, slide->Value) && !slide->Told.exchange(true)) {
                                     _fail(name);
                                 }
                             });
                         });
    }

    HMENU _build(const Items& items) {
        const HMENU menu = CreatePopupMenu();
        for (size_t i = 0; menu && i < items.size(); ++i) {
            if (i && items[i].Context != items[i - 1].Context) {
                AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
            }
            AppendMenuW(menu, MF_STRING, i + 1, items[i].Label.c_str());
        }
        return menu;
    }

    /// UI thread. Blocks in the menu's own loop; a press meanwhile finds `_open` set and drops.
    void _show(const Items& items) {
        const HMENU menu = _open ? nullptr : _build(items);
        if (!menu) {
            return;
        }

        _open = true;
        const HWND previous = GetForegroundWindow();
        const HWND owner = _ownerWindow();
        POINT at;
        GetCursorPos(&at);
        _takeForeground(owner);
        const auto chosen = static_cast<size_t>(
            TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTBUTTON, at.x, at.y, 0, owner, nullptr));
        // Without it the next click on the menu's owner is swallowed (KB135788)
        PostMessageW(owner, WM_NULL, 0, 0);
        DestroyMenu(menu);

        const ActionLibrary::MenuItem* picked = chosen ? &items[chosen - 1] : nullptr;
        if (picked && picked->Slider) {
            _slide(*picked, at);
        }
        _open = false;

        // The hidden owner holds the foreground and nothing else would take it back; a window the user clicked keeps it
        const HWND now = GetForegroundWindow();
        if ((!now || now == owner) && IsWindow(previous)) {
            SetForegroundWindow(previous);
        }
        if (picked && picked->Run) {
            Dispatcher::Post(picked->Run);
        }
    }

    constexpr ActionDesc MenuAction = {
        .Id = "ctx.menu",
        .Title = "Show actions menu",
        .Group = "Actions",
        .Flags = ActionFlags::NoSound,
        .ArgsLabel = "Context",
        .ArgsHint = "window - empty for all",
        .Make = [](const ActionContext& context) -> ActionFn {
            return [kind = context.Args] {
                // Resolved at the press: focus may have moved by the time the menu is up
                if (Items items = ActionLibrary::Menu(kind, *_config, *_feedback); !items.empty()) {
                    Dispatcher::ToUi([items = std::move(items)] { _show(items); });
                }
            };
        },
    };

} // anonymous namespace

namespace ContextMenu {

    void Register(Host& host) {
        _config = &host.Config;
        _feedback = &host.Fb;
        _instance = host.Instance;
        ActionRegistry::Add(MenuAction);
    }
}
