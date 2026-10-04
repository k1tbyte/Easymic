#include <cstdio>

#include "../Check.hpp"
#include "Core/Hotkeys/KeyNames.hpp"
#include "Features/Remap/RemapTable.hpp"

using Test::Check;

namespace {

    /// What pressing `keys` (the last one last) sends; 0 when it is left alone.
    uint64_t Sends(const std::vector<KeyRemap>& rules, const std::string_view keys, const std::string_view exe = {}) {
        const auto table = RemapTable::Build(rules);
        const uint64_t chord = KeyNames::Parse(keys);
        const RemapTable::Rule* rule = table->Find(LastKey(chord), chord, exe);
        return rule ? rule->To : 0;
    }

    uint64_t Sends(const std::vector<KeyRemap>& rules, const uint8_t vk, const std::string_view keys, const std::string_view exe = {}) {
        const auto table = RemapTable::Build(rules);
        const uint64_t chord = KeyNames::Parse(keys);
        const RemapTable::Rule* rule = table->Find(vk, chord, exe);
        return rule ? rule->To : 0;
    }

    uint64_t Keys(const std::string_view keys) {
        return KeyNames::Parse(keys);
    }

    void Triggers() {
        Check(LastKey(SingleKey('A')) == 'A' && LastKey(Keys("CTRL + ALT + H")) == 'H', "a key or a combination ends on its last key");
        Check(LastKey(0x04) == VK_LCONTROL && !LastKey(0x04 | 0x08) && !LastKey(0), "a modifier alone is its key, two are none");
        Check(IsTrigger(Keys("LWin + E")) && IsTrigger(Keys("RCTRL")) && !IsTrigger(Keys("CTRL + SHIFT")),
              "a trigger needs a key pressed last");
        Check(IsTrigger(Keys("MouseX1")) && IsTrigger(Keys("MouseMiddle")) && IsTrigger(Keys("CTRL + MouseLeft")),
              "a mouse button can be one");
        Check(!IsTrigger(Keys("MouseLeft")) && !IsTrigger(Keys("MouseRight")), "but never a plain left or right click");
    }

    void MouseButtons() {
        const std::vector<KeyRemap> clicks{{.From = "F1", .To = "MouseLeft"}, {.From = "MouseLeft", .To = "A"},
                                           {.From = "CapsLock", .To = "CTRL + MouseMiddle"}};
        Check(Sends(clicks, "F1") == Keys("MouseLeft") && Sends(clicks, "CapsLock") == Keys("CTRL + MouseMiddle"),
              "a key can send a click");
        Check(Sends(clicks, "MouseLeft") == 0, "a plain click is left alone");
        Check(RemapTable::Build(clicks)->Buttons, "a click sent needs the mouse hook");

        const std::vector<KeyRemap> buttons{{.From = "MouseX1", .To = "CTRL + C"}, {.From = "CTRL + MouseLeft", .To = "MouseMiddle"}};
        Check(Sends(buttons, "MouseX1") == Keys("CTRL + C") && Sends(buttons, "CTRL + MouseLeft") == Keys("MouseMiddle"),
              "a button fires alone or in a combination");
        Check(Sends(buttons, "SHIFT + MouseLeft") == 0, "and only on exactly its keys");
        Check(RemapTable::Build(buttons)->Buttons, "so the mouse hook is needed");

        const std::vector<KeyRemap> keysOnly{{.From = "F1", .To = "F2"}};
        Check(!RemapTable::Build(keysOnly)->Buttons, "keys only need no mouse hook");
    }

    void GlobalRule() {
        const std::vector<KeyRemap> rules{{.From = "CapsLock", .To = "CTRL"}, {.From = "RCTRL", .To = "SHIFT"}};
        Check(Sends(rules, "CapsLock") == Keys("CTRL"), "a global rule maps in every app");
        Check(Sends(rules, "CapsLock", "chrome.exe") == Keys("CTRL"), "and in a named one");
        Check(Sends(rules, "RCTRL") == Keys("SHIFT"), "a modifier can be remapped");
        Check(Sends(rules, "A") == 0, "other keys are left alone");
    }

    void AppRuleWinsOverGlobal() {
        const std::vector<KeyRemap> rules{{.From = "A", .To = "B"}, {.From = "A", .To = "C", .App = "Chrome.exe"}};
        Check(Sends(rules, "A", "chrome.exe") == Keys("C"), "the app's rule wins in that app");
        Check(Sends(rules, "A", "notepad.exe") == Keys("B"), "the global rule stays elsewhere");
        Check(Sends(rules, "A") == Keys("B"), "an unknown app gets the global rule");
    }

    void AppRuleAlone() {
        const std::vector<KeyRemap> rules{{.From = "A", .To = "B", .App = "C:\\Apps\\Game.EXE"}};
        Check(Sends(rules, "A", "game.exe") == Keys("B"), "the app is matched by its lowercase image name");
        Check(Sends(rules, "A", "chrome.exe") == 0 && Sends(rules, "A") == 0, "no other app maps it");
    }

    void KeysOntoThemselvesInAnApp() {
        const std::vector<KeyRemap> rules{{.From = "A", .To = "B"}, {.From = "A", .To = "A", .App = "game.exe"},
                                          {.From = "H", .To = "J"}, {.From = "CTRL + H", .To = "F5"},
                                          {.From = "CTRL + H", .To = "CTRL + H", .App = "game.exe"}};
        Check(Sends(rules, "A", "game.exe") == 0, "in an app it switches the global rule off");
        Check(Sends(rules, "A", "chrome.exe") == Keys("B"), "and only there");
        Check(Sends(rules, "CTRL + H", "game.exe") == 0, "a combination switched off is left alone, not taken as its key");
        Check(Sends({{.From = "A", .To = "A"}}, "A") == 0, "everywhere it is no rule");
        Check(!RemapTable::Build(std::vector<KeyRemap>{{.From = "A", .To = "A"}})->Any, "and alone it needs no hook");
    }

    void BadRulesAreSkipped() {
        const std::vector<KeyRemap> rules{{.From = "CTRL + SHIFT", .To = "B"}, {.From = "MouseRight", .To = "B"},
                                          {.From = "A", .To = "nonsense"}, {.From = "nonsense", .To = "B"},
                                          {.From = "", .To = ""}};
        Check(!RemapTable::Build(rules)->Any, "modifiers alone, a plain click or a stranger is no rule");
        Check(Sends(rules, "A") == 0, "so the key is left alone");
    }

    void FirstOfTwoWins() {
        const std::vector<KeyRemap> rules{{.From = "A", .To = "B"}, {.From = "A", .To = "C"},
                                          {.From = "A", .To = "B", .App = "x.exe"}, {.From = "A", .To = "C", .App = "x.exe"}};
        Check(Sends(rules, "A") == Keys("B") && Sends(rules, "A", "x.exe") == Keys("B"), "the first rule for a key and app wins");
    }

    void Combinations() {
        const std::vector<KeyRemap> rules{{.From = "CTRL + ALT + H", .To = "F5"}, {.From = "LWin + E", .To = "CTRL + SHIFT + Escape"},
                                          {.From = "F1", .To = "CTRL + SHIFT + T"}};
        Check(Sends(rules, "ALT + CTRL + H") == Keys("F5"), "a combination fires on its keys, modifiers in any order");
        Check(Sends(rules, "CTRL + ALT + SHIFT + H") == 0 && Sends(rules, "H") == 0, "and only on exactly them");
        Check(Sends(rules, "LWin + E") == Keys("CTRL + SHIFT + Escape"), "Win is a key held before the last one");
        Check(Sends(rules, "E") == 0 && Sends(rules, "LWin + A + E") == 0, "the other keys are part of it");
        Check(Sends(rules, "F1") == Keys("CTRL + SHIFT + T"), "a key can send a combination");
    }

    void CombinationBeforeTheKeyAlone() {
        const std::vector<KeyRemap> rules{{.From = "H", .To = "J", .App = "x.exe"}, {.From = "CTRL + H", .To = "F5"}};
        Check(Sends(rules, "CTRL + H", "x.exe") == Keys("F5"), "a combination wins over the key alone, even an app's");
        Check(Sends(rules, "SHIFT + H", "x.exe") == Keys("J"), "the key alone fires under other held keys");
        Check(Sends(rules, "H", "x.exe") == Keys("J") && Sends(rules, "H") == 0, "and alone, in its app only");
    }

    void ExactPrecedence() {
        // Tiers: comb app > comb global > single app > single global
        const std::vector<KeyRemap> rules{
            {.From = "H", .To = "F1"},
            {.From = "H", .To = "F2", .App = "app1.exe"},
            {.From = "CTRL + H", .To = "F3"},
            {.From = "CTRL + H", .To = "F4", .App = "app1.exe"},
        };
        Check(Sends(rules, "CTRL + H", "app1.exe") == Keys("F4"), "comb app beats all");
        Check(Sends(rules, "CTRL + H", "app2.exe") == Keys("F3"), "comb global beats single app");
        Check(Sends(rules, "CTRL + H") == Keys("F3"), "comb global in unknown app");
        Check(Sends(rules, "ALT + H", "app1.exe") == Keys("F2"), "single app beats single global on absent comb");
        Check(Sends(rules, "H", "app1.exe") == Keys("F2"), "single app matches");
        Check(Sends(rules, "ALT + H", "app2.exe") == Keys("F1"), "single global on absent comb");
        Check(Sends(rules, "H", "app2.exe") == Keys("F1"), "single global matches");
    }

    void ModifierOnlySingleKeys() {
        const std::vector<KeyRemap> rules{
            {.From = "RCTRL", .To = "SHIFT"},
            {.From = "RCTRL", .To = "ALT", .App = "game.exe"},
            {.From = "LSHIFT", .To = "CTRL"},
        };
        Check(Sends(rules, "RCTRL", "game.exe") == Keys("ALT"), "modifier single key remapped in named app");
        Check(Sends(rules, "RCTRL", "other.exe") == Keys("SHIFT"), "modifier single key remapped globally");
        Check(Sends(rules, "RCTRL") == Keys("SHIFT"), "modifier single key with unknown app");
        Check(Sends(rules, VK_RCONTROL, "ALT + RCTRL", "game.exe") == Keys("ALT"), "held modifier falls back to single key in app");
        Check(Sends(rules, VK_RCONTROL, "ALT + RCTRL", "other.exe") == Keys("SHIFT"), "held modifier falls back to single key globally");
        Check(Sends(rules, "LSHIFT") == Keys("CTRL"), "left modifier single key remapped");
    }

    void ArbitraryAbsentChordsWithFallback() {
        const std::vector<KeyRemap> rules{
            {.From = "A", .To = "B"},
            {.From = "F12", .To = "Escape"},
        };
        Check(Sends(rules, "CTRL + A") == Keys("B"), "single key fires under held Ctrl");
        Check(Sends(rules, "CTRL + ALT + A") == Keys("B"), "single key fires under held Ctrl+Alt");
        Check(Sends(rules, "SHIFT + ALT + A") == Keys("B"), "single key fires under held Shift+Alt");
        Check(Sends(rules, "CTRL + F12") == Keys("Escape"), "function key fires under held Ctrl");
        Check(Sends(rules, "CTRL + ALT + F12") == Keys("Escape"), "function key fires under multiple modifiers");
        Check(Sends(rules, "CTRL + Z") == 0, "absent key with modifiers is left alone");
        Check(Sends(rules, "Z") == 0, "absent key alone is left alone");
    }

    void IdentityCancellation() {
        const std::vector<KeyRemap> rules{
            {.From = "A", .To = "B"},
            {.From = "A", .To = "A", .App = "editor.exe"},
            {.From = "CTRL + H", .To = "F5"},
            {.From = "CTRL + H", .To = "CTRL + H", .App = "editor.exe"},
            {.From = "H", .To = "J"},
        };
        Check(Sends(rules, "A", "editor.exe") == 0, "single app identity cancels global remap");
        Check(Sends(rules, "CTRL + A", "editor.exe") == 0, "single app identity prevents fallback on chord");
        Check(Sends(rules, "A", "browser.exe") == Keys("B"), "single global active in other apps");
        Check(Sends(rules, "CTRL + A", "browser.exe") == Keys("B"), "single global fallback active in other apps");

        Check(Sends(rules, "CTRL + H", "editor.exe") == 0, "comb app identity cancels global comb");
        Check(Sends(rules, "CTRL + H", "browser.exe") == Keys("F5"), "comb active in other apps");
        Check(Sends(rules, "ALT + H", "editor.exe") == Keys("J"), "uncancelled chords fall back to single key");
    }

    void Duplicates() {
        const std::vector<KeyRemap> rules{
            {.From = "A", .To = "B"},
            {.From = "A", .To = "C"},
            {.From = "A", .To = "D", .App = "app.exe"},
            {.From = "A", .To = "E", .App = "app.exe"},
            {.From = "CTRL + H", .To = "F1"},
            {.From = "CTRL + H", .To = "F2"},
            {.From = "X", .To = "Y", .App = "dup.exe"},
            {.From = "X", .To = "X", .App = "dup.exe"},
            {.From = "Z", .To = "Z", .App = "dup.exe"},
            {.From = "Z", .To = "Y", .App = "dup.exe"},
        };
        Check(Sends(rules, "A") == Keys("B"), "first global rule wins");
        Check(Sends(rules, "A", "app.exe") == Keys("D"), "first app rule wins");
        Check(Sends(rules, "CTRL + H") == Keys("F1"), "first combination rule wins");
        Check(Sends(rules, "X", "dup.exe") == Keys("Y"), "rule kept over later identity duplicate");
        Check(Sends(rules, "Z", "dup.exe") == 0, "identity kept over later remap duplicate");
    }

    void ManyPerAppRulesOnSameKey() {
        std::vector<KeyRemap> rules;
        rules.push_back({.From = "A", .To = "B"});
        for (int i = 0; i < 100; ++i) {
            char appName[32];
            std::snprintf(appName, sizeof(appName), "app%d.exe", i);
            rules.push_back({.From = "A", .To = "F1", .App = appName});
        }
        const auto table = RemapTable::Build(rules);
        Check(table->Any, "table has rules");
        Check(table->Keys['A'].Any, "key A has rules");
        Check(table->Keys['A'].Apps, "key A has app rules");

        Check(Sends(rules, "A", "app0.exe") == Keys("F1"), "first of many app rules matches");
        Check(Sends(rules, "A", "app50.exe") == Keys("F1"), "middle of many app rules matches");
        Check(Sends(rules, "A", "app99.exe") == Keys("F1"), "last of many app rules matches");
        Check(Sends(rules, "A", "other.exe") == Keys("B"), "unmatched app falls back to global");
        Check(Sends(rules, "CTRL + A", "app50.exe") == Keys("F1"), "chord falls back to single-key app rule");
        Check(Sends(rules, "CTRL + A", "other.exe") == Keys("B"), "chord falls back to single-key global rule");
    }
}

int main() {
    Triggers();
    MouseButtons();
    GlobalRule();
    AppRuleWinsOverGlobal();
    AppRuleAlone();
    KeysOntoThemselvesInAnApp();
    BadRulesAreSkipped();
    FirstOfTwoWins();
    Combinations();
    CombinationBeforeTheKeyAlone();
    ExactPrecedence();
    ModifierOnlySingleKeys();
    ArbitraryAbsentChordsWithFallback();
    IdentityCancellation();
    Duplicates();
    ManyPerAppRulesOnSameKey();
    if (Test::Failures) {
        std::printf("%d failed\n", Test::Failures);
        return 1;
    }
    std::printf("RemapTableTest ok\n");
    return 0;
}
