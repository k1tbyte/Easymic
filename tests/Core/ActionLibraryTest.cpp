#include <cstdio>

#include "../Check.hpp"
#include "Core/ActionLibrary.hpp"
#include "Core/Feedback.hpp"

namespace {

    using Test::Check;

    constexpr ContextTarget Focused = 7;

    ContextTarget _focused() { return Focused; }
    ContextTarget _nothing() { return 0; }

    int _globalRuns = 0;
    ContextTarget _lastTarget = 0;
    std::wstring _posted;

    TargetFn _record(const ActionContext&) {
        return [](const ContextTarget target) { _lastTarget = target; return true; };
    }

    TargetFn _fails(const ActionContext&) {
        return [](ContextTarget) { return false; };
    }

    /// Declines unless it has an argument, like a verb with a required one.
    TargetFn _needsArgs(const ActionContext& context) {
        return context.Args.empty() ? TargetFn{} : TargetFn{[](ContextTarget) { return true; }};
    }

    void _register() {
        Contexts::Kinds = {{"window", L"Window", _focused}, {"file", L"File", _nothing}, {"text", L"Text", _focused}};
        ActionRegistry::All = {
            {.Id = "mic.mute", .Title = "Mute", .Make = [](const ActionContext&) -> ActionFn { return [] { ++_globalRuns; }; }},
            {.Id = "window.pin", .Title = "Pin", .Context = "window", .MakeOn = _record,
             .Label = [](ContextTarget) -> std::wstring { return L"Unpin"; }},
            {.Id = "text.copy", .Title = "Copy", .Context = "text", .MakeOn = _record},
            {.Id = "file.open", .Title = "Open", .Context = "file", .MakeOn = _record},
            {.Id = "window.fail", .Title = "Fail", .Context = "window", .MakeOn = _fails},
            {.Id = "window.opacity", .Title = "Opacity", .Context = "window", .MakeOn = _needsArgs,
             .Min = 10, .Max = 100, .Get = [](ContextTarget) { return 50; }, .Set = [](ContextTarget, int) { return true; }},
            {.Id = "window.move", .Title = "Move", .Flags = ActionFlags::NeedsArgs, .Context = "window", .MakeOn = _needsArgs},
            {.Id = "launcher.run", .Title = "Run", .Flags = ActionFlags::NeedsArgs,
             .Make = [](const ActionContext&) -> ActionFn { return [] {}; }},
        };
    }

    std::string _ids(const AppConfig& config) {
        std::string ids;
        for (const ActionEntry& entry : config.Actions) {
            ids += entry.Id + ' ';
        }
        return ids;
    }

    std::string _names(const std::vector<ActionLibrary::MenuItem>& items) {
        std::string names;
        for (const auto& item : items) {
            names += item.Name + ' ';
        }
        return names;
    }

    void _seed() {
        AppConfig config;
        ActionLibrary::Seed(config);
        Check(_ids(config) == "mic.mute window.pin text.copy file.open window.fail window.opacity ",
              "every verb that works without arguments is offered once, in registration order");
        Check(config.Actions[1].InMenu && !config.Actions[0].InMenu, "a context verb starts in the menu, a global one does not");
        Check(config.SeededVerbs.size() == 6 && !config.SeededVerbs.contains("launcher.run"),
              "a verb that needs arguments is not recorded: nothing was offered");

        ActionLibrary::Seed(config);
        Check(config.Actions.size() == 6, "a second pass adds nothing");

        config.Actions.erase(config.Actions.begin());
        ActionLibrary::Seed(config);
        Check(config.Actions.size() == 5, "a deleted action stays deleted");

        ActionRegistry::Add({.Id = "later.verb", .Title = "Later", .Make = [](const ActionContext&) -> ActionFn { return [] {}; }});
        ActionLibrary::Seed(config);
        Check(config.Actions.back().Id == "later.verb", "a verb registered later shows up");
        ActionRegistry::All.pop_back();
    }

    void _lookup() {
        AppConfig config;
        config.Actions = {{.Id = "window.pin"}, {.Id = "window.pin.2"}};
        Check(ActionLibrary::NewId(config, "window.pin") == "window.pin.3", "a taken id counts up");
        Check(ActionLibrary::NewId(config, "text.copy") == "text.copy", "a free id is the verb's own");
        Check(ActionLibrary::Find(config, "window.pin.2") == &config.Actions[1] && !ActionLibrary::Find(config, "nope"),
              "Find returns the entry or null");
    }

    AppConfig _library() {
        AppConfig config;
        config.Actions = {
            {.Id = "p", .Name = "Pin", .Verb = "window.pin", .InMenu = true},
            {.Id = "c", .Name = "Copy", .Verb = "text.copy", .InMenu = true},
            {.Id = "o", .Name = "Open", .Verb = "file.open", .InMenu = true},
            {.Id = "p2", .Name = "Pin again", .Verb = "window.pin", .InMenu = true},
            {.Id = "hidden", .Name = "Hidden", .Verb = "window.fail", .InMenu = false},
            {.Id = "gone", .Name = "Gone", .Verb = "no.such.verb", .InMenu = true},
            {.Id = "mute", .Name = "Mute", .Verb = "mic.mute", .InMenu = true},
            {.Id = "slider", .Name = "Fade", .Verb = "window.opacity", .InMenu = true},
            {.Id = "set", .Name = "Fixed", .Verb = "window.opacity", .Args = "50", .InMenu = true},
            {.Id = "bad", .Name = "Bad", .Verb = "window.move", .InMenu = true},
        };
        return config;
    }

    void _menu() {
        AppConfig config = _library();
        Feedback feedback(config);

        const auto all = ActionLibrary::Menu({}, config, feedback);
        Check(_names(all) == "Pin Pin again Fade Fixed Copy ",
              "contexts in registration order, the library's order inside; unresolved, unticked, unknown, global and declined entries are left out");
        Check(!all.empty() && all[0].Target == Focused && all[0].Context == "window", "the target is what the context resolved");
        Check(_names(ActionLibrary::Menu("text", config, feedback)) == "Copy ", "a context filter keeps that context only");
        Check(ActionLibrary::Menu("file", config, feedback).empty(), "a filtered context that did not resolve is empty");
        Check(ActionLibrary::Menu("nope", config, feedback).empty(), "an unknown context is empty");

        Check(all[0].Label == L"Unpin", "the verb's live wording stands in for its own title");
        Check(all[1].Label == L"Pin again", "a name the user chose is kept");
        Check(all[2].Slider && !all[2].Run && all[2].Label == L"Fade...", "no arguments on a slider verb asks in a popup");
        Check(!all[3].Slider && all[3].Run, "arguments on a slider verb run it directly");

        all[0].Run();
        Check(_lastTarget == Focused, "a pick runs on the target the menu took");
    }

    void _handler() {
        AppConfig config = _library();
        Feedback feedback(config);
        feedback.Bind(nullptr, [](std::wstring text) { _posted = std::move(text); });
        const std::string none;
        const ActionContext context{none, none, feedback};

        _lastTarget = 0;
        ActionLibrary::Handler(*ActionRegistry::Find("window.pin"), context, "Pin")();
        Check(_lastTarget == Focused, "without a target a context verb resolves it at the press");

        _lastTarget = 0;
        ActionLibrary::Handler(*ActionRegistry::Find("window.pin"), context, "Pin", 9)();
        Check(_lastTarget == 9, "a given target is used as it is");

        _lastTarget = 0;
        ActionLibrary::Handler(*ActionRegistry::Find("file.open"), context, "Open")();
        Check(_lastTarget == 0, "nothing in focus does nothing");

        _posted.clear();
        ActionLibrary::Handler(*ActionRegistry::Find("window.fail"), context, "Fail")();
        Check(_posted == L"Fail failed", "a verb that fails tells the user");

        Check(!ActionLibrary::Handler(*ActionRegistry::Find("window.move"), context, "Move"), "a verb that declines its arguments is empty");

        _globalRuns = 0;
        ActionLibrary::Handler(*ActionRegistry::Find("mic.mute"), context, "Mute", 9)();
        Check(_globalRuns == 1, "a verb without a context runs as it is");
    }
}

int main() {
    _register();
    _seed();
    _lookup();
    _menu();
    _handler();

    std::printf(Test::Failures ? "%d check(s) failed\n" : "all action library checks passed\n", Test::Failures);
    return Test::Failures ? 1 : 0;
}
