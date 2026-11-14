#include <cstdio>
#include <string>

#include "../Check.hpp"
#include "Core/AppConfigJson.hpp"
#include "Core/SettingsHost.hpp"

int main() {
    using Test::Check;

    AppConfig cfg;
    const auto defaults = cfg.Keyboard;
    Check(defaults.AutoCorrect == AutoCorrectMode::Off && defaults.Exclude.empty() && !defaults.Threshold
              && !defaults.LogDecisions && defaults.PackA.empty() && defaults.PackB.empty()
              && defaults.Learned == LearnedWords{} && defaults.FixSound.empty() && !defaults.FixNotification,
          "keyboard defaults are off and empty");
    Check(defaults.SkipPasswords && defaults.SkipFullscreen && defaults.FrequencyAnalysis,
          "keyboard guards are on by default");
    Check(defaults.Snippets.empty() && defaults.ExpandOn == SnippetKey::Space, "no snippets, expanding on Space");

    Bind<&AppConfig::Keyboard, &KeyboardSettings::AutoCorrect>().Set(cfg, 2);
    Bind<&AppConfig::Keyboard, &KeyboardSettings::Exclude>().Text(cfg) = "notepad.exe, chrome.exe";
    Bind<&AppConfig::Keyboard, &KeyboardSettings::Threshold>().Set(cfg, 42);
    Bind<&AppConfig::Keyboard, &KeyboardSettings::LogDecisions>().Set(cfg, true);
    cfg.Keyboard.PackA = "en.pack";
    cfg.Keyboard.PackB = "ru.pack";
    cfg.Keyboard.Learned.Rules = {{.Text = ",he["}, {.Text = "ofc", .Always = false},
                                  {.Text = "Gh", .Match = WordMatch::Contains, .CaseSensitive = true, .Always = false},
                                  {.Text = "ghb", .Match = WordMatch::StartsWith, .Immediate = true}};
    cfg.Keyboard.Snippets = {{.Trigger = "gitrb", .Text = "git fetch && git stash && git rebase && git stash pop"}};
    cfg.Keyboard.ExpandOn = SnippetKey::Tab;
    cfg.Keyboard.FixSound = "Tick";
    cfg.Keyboard.FixSoundVolume = 30;
    cfg.Keyboard.FixNotification = true;
    cfg.Keyboard.SkipFullscreen = false;
    cfg.Keyboard.FrequencyAnalysis = false;

    std::string json;
    const bool written = !glz::write_json(cfg, json);
    Check(written && json.contains(R"("AutoCorrect":"MidWord")") && json.contains(R"("Match":"Contains")")
              && json.contains(R"("Immediate":true)") && !json.contains(R"("Always":[)")
              && json.contains(R"("ExpandOn":"Tab")") && json.contains(R"("Trigger":"gitrb")"),
          "keyboard serialization");

    AppConfig loaded;
    Check(!glz::read_json(loaded, json) && loaded.Keyboard == cfg.Keyboard, "keyboard round-trip");

    AppConfig old;
    Check(!glz::read_json(old, std::string{R"({"Keyboard":{"ShowLayout":true}})"}) && old.Keyboard.ShowLayout
              && old.Keyboard.AutoCorrect == AutoCorrectMode::Off && old.Keyboard.PackA.empty()
              && old.Keyboard.PackB.empty() && old.Keyboard.Learned == LearnedWords{} && old.Keyboard.Snippets.empty()
              && old.Keyboard.ExpandOn == SnippetKey::Space,
          "keyboard missing-fields fallback");
    Check(!glz::read_json(old, std::string{R"({"Keyboard":{"Learned":{"Rules":[{"Text":"ghb","Match":"StartsWith"}]}}})"})
              && old.Keyboard.Learned.Rules.size() == 1 && !old.Keyboard.Learned.Rules[0].Immediate,
          "old rules still wait for Space");

    if (Test::Failures) {
        return 1;
    }
    std::puts("keyboard config checks passed");
}
