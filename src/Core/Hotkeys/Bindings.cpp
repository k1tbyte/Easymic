#include "Bindings.hpp"

#include <windows.h>

#include <utility>

#include "ActionLibrary.hpp"
#include "Feedback.hpp"
#include "Windowing/Foreground.hpp"
#include "HotkeyService.hpp"
#include "KeyNames.hpp"

namespace Bindings {

namespace {

    HotkeyService::HotkeyBinding _hotkey(const HotkeyTrigger& trigger, const ActionEntry& entry,
                                         const ActionDesc& desc, const ActionContext& context, ActionFn handler) {
        const bool edits = HasFlag(desc.Flags, ActionFlags::EditsText);
        const bool announcesItself = HasFlag(desc.Flags, ActionFlags::RunsCommand);
        // An edit's handler runs on the edit lane: the wrapper only plays its sound and text once it lands
        ActionFn run = context.Fb.Wrap(edits ? ActionFn{} : std::move(handler), entry.Sound, entry.SoundVolume,
                                       announcesItself ? std::string{} : context.Notification);

        // The key that fires an edit must not reach the app: the edit assumes the text still ends where the word did
        if (edits) {
            return {.onPress = std::move(run), .onEdit = std::move(handler), .block = true};
        }
        if (desc.MakeRelease) {
            return {.onPress = std::move(run), .onRelease = desc.MakeRelease(context), .block = trigger.Block};
        }
        if (trigger.OnRelease) {
            return {.onRelease = std::move(run), .block = trigger.Block, .tapOnly = trigger.TapOnly};
        }
        return {.onPress = std::move(run), .block = trigger.Block};
    }

} // anonymous namespace

void Apply(const AppConfig& config, Feedback& feedback) {
    for (const Binding& binding : config.Bindings) {
        const ActionEntry* const entry = ActionLibrary::Find(config, binding.Action);
        const ActionDesc* const desc = entry ? ActionRegistry::Find(entry->Verb) : nullptr;
        const uint64_t mask = KeyNames::Parse(binding.Trigger.Keys);
        if (!mask || !desc) {
            continue;
        }

        const std::string notification = entry->ShowNotification
            ? Feedback::Compose(entry->Notification, desc->DefaultNotification, entry->Name, KeyNames::Format(mask))
            : std::string{};
        const ActionContext context{entry->Args, notification, feedback};
        ActionFn handler = ActionLibrary::Handler(*desc, context, entry->Name);
        if (!handler) {
            continue;
        }

        HotkeyService::RegisterHotkey(mask, binding.Trigger.Presses ? binding.Trigger.Presses : 1,
                                      _hotkey(binding.Trigger, *entry, *desc, context, std::move(handler)),
                                      Foreground::CanonicalApp(binding.Trigger.App));
    }

    HotkeyService::Publish();
}

}
