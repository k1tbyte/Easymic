#pragma once

#include <algorithm>
#include <string>
#include <string_view>
#include <vector>

#include "ActionRegistry.hpp"
#include "AppConfig.hpp"

class Feedback;

/// The user's actions: config entries that point at verbs. Hotkeys and the actions menu run them through here.
namespace ActionLibrary {

    inline const ActionEntry* Find(const AppConfig& config, const std::string_view id) {
        const auto it = std::ranges::find_if(config.Actions, [id](const ActionEntry& entry) { return entry.Id == id; });
        return it == config.Actions.end() ? nullptr : &*it;
    }

    /// The first free id for an entry of `verb`: its own, then `verb.2`, `verb.3`.
    inline std::string NewId(const AppConfig& config, const std::string_view verb) {
        std::string id(verb);
        for (int n = 2; Find(config, id); ++n) {
            id = std::string(verb) + '.' + std::to_string(n);
        }
        return id;
    }

    /// A ready-made entry for every verb the config was not offered yet, in the menu when it has a context.
    inline void Seed(AppConfig& config) {
        for (const ActionDesc& desc : ActionRegistry::All) {
            if (HasFlag(desc.Flags, ActionFlags::NeedsArgs) || !config.SeededVerbs.emplace(desc.Id).second) {
                continue;
            }
            config.Actions.push_back({.Id = NewId(config, desc.Id),
                                      .Name = std::string(desc.Title),
                                      .Verb = std::string(desc.Id),
                                      .Sound = std::string(desc.DefaultSound),
                                      .InMenu = !desc.Context.empty()});
        }
    }

    /// The one place a verb becomes a runnable; empty when it declines its arguments. A context verb takes `target`
    /// as it is (a menu already took the foreground, so resolving again would find our own window), or without one
    /// resolves it on the worker at the press. No target means nothing happens.
    ActionFn Handler(const ActionDesc& desc, const ActionContext& context, std::string_view name,
                     ContextTarget target = 0);

    /// A row of the actions menu, built on the worker at the press.
    struct MenuItem {
        std::string_view Context;
        std::string Name;
        std::wstring Label;
        ContextTarget Target = 0;
        /// A slider entry: Run is empty and the popup drives Set.
        const ActionDesc* Slider = nullptr;
        /// Sound and notification included.
        ActionFn Run;
    };

    /// Contexts in registration order, then the library's. An empty `context` takes every one that resolved.
    std::vector<MenuItem> Menu(std::string_view context, const AppConfig& config, Feedback& feedback);
}
