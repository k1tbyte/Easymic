#pragma once

#include <set>
#include <string>
#include <windows.h>

#include "AppConfig.hpp"

struct ActionLayout {
    std::string Title;
    /// Empty: the action takes no argument and the row is not there.
    std::string ArgsLabel;
    std::string ArgsHint;
    bool RunsCommand = false;
    bool HasSound = true;
    bool HoldOnly = false;
    bool AllowDelete = false;
};

namespace ActionDialog {

    enum class Result { Cancel, Save, Delete };

    /// Edits the action in place: name, argument, sound, notification. A caller that gets anything but Save discards it.
    Result EditAction(HINSTANCE instance, HWND owner, ActionEntry& entry, const ActionLayout& layout,
                      std::set<std::string>& recentSounds);

    /// Edits the trigger in place: hotkey, app, presses, release, block.
    Result EditTrigger(HINSTANCE instance, HWND owner, HotkeyTrigger& trigger, const ActionLayout& layout);
}
