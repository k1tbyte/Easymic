#include "ActionEditor.hpp"

#include <algorithm>
#include <utility>

#include "Core/ActionLibrary.hpp"
#include "Str.hpp"

bool ActionEditor::Creatable(const AppConfig& config, const ActionDesc& verb) {
    const bool takesArgs = !verb.ArgsLabel.empty() || HasFlag(verb.Flags, ActionFlags::RunsCommand | ActionFlags::NeedsArgs);
    return takesArgs || std::ranges::none_of(config.Actions, [&verb](const ActionEntry& entry) { return entry.Verb == verb.Id; });
}

const ActionDesc* ActionEditor::PickVerb(HWND owner, const std::function<bool(const ActionDesc&)>& accept) {
    HMENU menu = CreatePopupMenu();
    std::string_view group;
    bool any = false;
    for (size_t i = 0; i < ActionRegistry::All.size(); i++) {
        const ActionDesc& desc = ActionRegistry::All[i];
        if (!accept(desc)) {
            continue;
        }
        // Registration order is the module order in main: a group's actions are contiguous
        if (any && desc.Group != group) {
            AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
        }
        group = desc.Group;
        any = true;
        AppendMenuW(menu, MF_STRING, i + 1, Str::Utf8ToWide(std::string{desc.Title}).c_str());
    }

    POINT cursor;
    GetCursorPos(&cursor);
    const int chosen = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY, cursor.x, cursor.y, 0, owner, nullptr);
    DestroyMenu(menu);
    return chosen ? &ActionRegistry::All[chosen - 1] : nullptr;
}

ActionDialog::Result ActionEditor::Edit(HWND owner, AppConfig& config, ActionEntry& entry, const bool allowDelete) {
    const ActionDesc* const desc = ActionRegistry::Find(entry.Verb);
    const bool runsCommand = desc && HasFlag(desc->Flags, ActionFlags::RunsCommand);

    const ActionLayout layout{
        .Title = entry.Name.empty() ? "New action" : entry.Name,
        // A verb no module registered still shows its argument: it cannot fire, and a labelled row the user can fix beats a hidden one
        .ArgsLabel = desc ? (runsCommand ? "" : std::string{desc->ArgsLabel})
                          : (entry.Args.empty() ? "" : "Argument"),
        .ArgsHint = desc ? std::string{desc->ArgsHint} : "",
        .RunsCommand = runsCommand,
        .HasSound = !desc || !HasFlag(desc->Flags, ActionFlags::NoSound),
        .AllowDelete = allowDelete,
    };

    ActionEntry edited = entry;
    if (edited.Notification.empty()) {
        edited.Notification = desc ? std::string{desc->DefaultNotification}
                                   : std::string{ActionRegistry::DefaultNotification};
    }

    const auto result = ActionDialog::EditAction(GetModuleHandleW(nullptr), owner, edited, layout, config.RecentSounds);
    if (result == ActionDialog::Result::Save) {
        entry = std::move(edited);
    }
    return result;
}

std::string ActionEditor::Create(HWND owner, AppConfig& config, const ActionDesc& verb) {
    ActionEntry entry{.Id = ActionLibrary::NewId(config, verb.Id),
                      .Name = std::string{verb.Title},
                      .Verb = std::string{verb.Id},
                      .Sound = std::string{verb.DefaultSound},
                      .InMenu = !verb.Context.empty()};
    if (Edit(owner, config, entry, false) != ActionDialog::Result::Save) {
        return {};
    }

    std::string id = entry.Id;
    config.Actions.push_back(std::move(entry));
    return id;
}

bool ActionEditor::IsUsed(const AppConfig& config, const std::string_view id) {
    return std::ranges::any_of(config.Bindings, [id](const Binding& binding) { return binding.Action == id; });
}

void ActionEditor::Remove(AppConfig& config, const std::string_view id) {
    std::erase_if(config.Bindings, [id](const Binding& binding) { return binding.Action == id; });
    std::erase_if(config.Actions, [id](const ActionEntry& entry) { return entry.Id == id; });
}
