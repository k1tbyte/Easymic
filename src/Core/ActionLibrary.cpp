#include "ActionLibrary.hpp"

#include <utility>

#include "Feedback.hpp"
#include "Platform/Str.hpp"

namespace ActionLibrary {

    ActionFn Handler(const ActionDesc& desc, const ActionContext& context, const std::string_view name,
                     const ContextTarget target) {
        if (!desc.MakeOn) {
            return desc.Make ? desc.Make(context) : ActionFn{};
        }

        TargetFn on = desc.MakeOn(context);
        if (!on) {
            return {};
        }
        // Held by the worker alone, which is joined before Feedback dies
        return [on = std::move(on), kind = Contexts::Find(desc.Context), target, name = std::string(name),
                feedback = &context.Fb] {
            const ContextTarget at = target ? target : (kind ? kind->Resolve() : 0);
            if (at && !on(at)) {
                feedback->Post(name + " failed");
            }
        };
    }

    std::vector<MenuItem> Menu(const std::string_view context, const AppConfig& config, Feedback& feedback) {
        std::vector<MenuItem> items;
        for (const ContextKind& kind : Contexts::Kinds) {
            if (!context.empty() && kind.Id != context) {
                continue;
            }

            bool resolved = false;
            ContextTarget target = 0;
            for (const ActionEntry& entry : config.Actions) {
                const ActionDesc* const desc = ActionRegistry::Find(entry.Verb);
                if (!entry.InMenu || !desc || desc->Context != kind.Id) {
                    continue;
                }
                if (!std::exchange(resolved, true)) {
                    target = kind.Resolve();
                }
                if (!target) {
                    break;
                }

                const std::string notification = entry.ShowNotification
                    ? Feedback::Compose(entry.Notification, desc->DefaultNotification, entry.Name, {})
                    : std::string{};
                const ActionContext verbContext{entry.Args, notification, feedback};
                const bool slider = desc->Set && entry.Args.empty();

                MenuItem item{.Context = kind.Id, .Name = entry.Name, .Target = target, .Slider = slider ? desc : nullptr};
                if (!slider) {
                    ActionFn run = Handler(*desc, verbContext, entry.Name, target);
                    if (!run) {
                        continue;
                    }
                    item.Run = feedback.Wrap(std::move(run), entry.Sound, entry.SoundVolume, notification);
                }
                // The verb's live wording stands in for its own name only: a name the user chose is theirs
                item.Label = desc->Label && entry.Name == desc->Title ? desc->Label(target)
                                                                      : Str::Utf8ToWide(entry.Name) + (slider ? L"..." : L"");
                items.push_back(std::move(item));
            }
        }
        return items;
    }
}
