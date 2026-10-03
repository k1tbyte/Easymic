#include "WindowTools.hpp"

#include <algorithm>
#include <charconv>
#include <optional>
#include <string>

#include "Core/ActionRegistry.hpp"
#include "WindowStyle.hpp"

namespace {

    HWND _window(const ContextTarget target) {
        return reinterpret_cast<HWND>(target);
    }

    template <bool (*Is)(HWND), bool (*Set)(HWND, bool)>
    TargetFn _toggle(const ActionContext&) {
        return [](const ContextTarget target) {
            const HWND window = _window(target);
            return Set(window, !Is(window));
        };
    }

    /// "50" sets the percentage, "+10" and "-10" step it.
    TargetFn _opacity(const ActionContext& context) {
        std::string_view text = context.Args;
        const bool relative = text.starts_with('+') || text.starts_with('-');
        if (text.starts_with('+')) {
            text.remove_prefix(1);
        }
        int value = 0;
        const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
        if (error != std::errc{} || end != text.data() + text.size()) {
            return {};
        }
        return [value, relative](const ContextTarget target) {
            const HWND window = _window(target);
            return WindowStyle::SetOpacity(window, std::clamp((relative ? WindowStyle::Opacity(window) : 0) + value, 10, 100));
        };
    }

    constexpr ActionDesc Actions[] = {
        {.Id = "window.pin",
         .Title = "Pin on top",
         .Group = "Window",
         .Context = Contexts::WindowKind,
         .MakeOn = _toggle<WindowStyle::Pinned, WindowStyle::SetPinned>,
         .Label = [](const ContextTarget target) -> std::wstring {
             return WindowStyle::Pinned(_window(target)) ? L"Unpin from top" : L"Pin on top";
         }},

        {.Id = "window.capture",
         .Title = "Exclude from capture",
         .Group = "Window",
         .Context = Contexts::WindowKind,
         .MakeOn = _toggle<WindowStyle::Excluded, WindowStyle::SetExcluded>,
         .Label = [](const ContextTarget target) -> std::wstring {
             return WindowStyle::Excluded(_window(target)) ? L"Include in capture" : L"Exclude from capture";
         }},

        {.Id = "window.opacity",
         .Title = "Opacity",
         .Group = "Window",
         .ArgsLabel = "Opacity %",
         .ArgsHint = "10-100, +10 or -10 - empty asks in the menu",
         .Context = Contexts::WindowKind,
         .MakeOn = _opacity,
         .Label = [](const ContextTarget target) -> std::wstring {
             return L"Opacity (" + std::to_wstring(WindowStyle::Opacity(_window(target))) + L"%)...";
         },
         .Min = 10,
         .Max = 100,
         .Get = [](const ContextTarget target) { return WindowStyle::Opacity(_window(target)); },
         .Set = [](const ContextTarget target, const int percent) {
             return WindowStyle::SetOpacity(_window(target), percent);
         }},

        {.Id = "window.click_through",
         .Title = "Click-through",
         .Group = "Window",
         .Context = Contexts::WindowKind,
         .MakeOn = _toggle<WindowStyle::ClickThrough, WindowStyle::SetClickThrough>,
         .Label = [](const ContextTarget target) -> std::wstring {
             return WindowStyle::ClickThrough(_window(target)) ? L"Make clickable" : L"Make click-through";
         }},

        {.Id = "window.hide",
         .Title = "Hide from Alt+Tab and taskbar",
         .Group = "Window",
         .Context = Contexts::WindowKind,
         .MakeOn = _toggle<WindowStyle::Hidden, WindowStyle::SetHidden>,
         .Label = [](const ContextTarget target) -> std::wstring {
             return WindowStyle::Hidden(_window(target)) ? L"Show in Alt+Tab and taskbar"
                                                         : L"Hide from Alt+Tab and taskbar";
         }},
    };

} // anonymous namespace

namespace WindowTools {

    void Register(Host&) {
        for (const auto& desc : Actions) {
            ActionRegistry::Add(desc);
        }
    }
}
