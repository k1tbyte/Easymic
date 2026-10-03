#pragma once

#include <functional>
#include <string>
#include <string_view>
#include <windows.h>

#include "ActionDialog.hpp"
#include "AppConfig.hpp"
#include "Core/ActionRegistry.hpp"

/// What the Actions and Hotkeys pages share: choosing a verb, editing an entry, dropping one.
namespace ActionEditor {

    /// A verb that takes no argument would only repeat its action, so it is offered again once that action is gone.
    bool Creatable(const AppConfig& config, const ActionDesc& verb);

    /// A popup of the verbs `accept` takes, at the cursor; null when dismissed.
    const ActionDesc* PickVerb(HWND owner, const std::function<bool(const ActionDesc&)>& accept);

    /// Edits `entry` in place. Delete is the caller's: it knows where the entry lives.
    ActionDialog::Result Edit(HWND owner, AppConfig& config, ActionEntry& entry, bool allowDelete);

    /// A new entry of `verb` with its defaults, added once the dialog is saved: its id, empty when cancelled.
    std::string Create(HWND owner, AppConfig& config, const ActionDesc& verb);

    /// The entry and the bindings that point at it.
    void Remove(AppConfig& config, std::string_view id);

    bool IsUsed(const AppConfig& config, std::string_view id);
}
