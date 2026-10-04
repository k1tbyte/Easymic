#include <bitset>
#include <cstdio>
#include <string>
#include <vector>

#include "../Check.hpp"
#include "Core/Hotkeys/KeyNames.hpp"
#include "Core/Input/Router.hpp"
#include "Features/Remap/RemapState.hpp"

using Test::Check;
using namespace Input;

namespace {

    constexpr uint8_t Ctrl = VK_LCONTROL, Win = VK_LWIN, Middle = VK_MBUTTON, X1 = VK_XBUTTON1;

    RemapState _state;
    size_t _remap, _probe;
    /// The keys the app believes down, and what reached it, in order.
    std::bitset<256> _down;
    std::string _log;
    int _unbalanced = 0, _repeats = 0;
    /// The stage after remap: records what reaches it, eats the downs of one key.
    std::string _seen;
    uint8_t _eat = 0;

    void App(const uint8_t vk, const bool down) {
        char text[8];
        std::snprintf(text, sizeof text, "%s%02X ", down ? "+" : "-", vk);
        _log += text;
        _unbalanced += !down && !_down[vk];
        _repeats += down && _down[vk];
        _down[vk] = down;
    }

    bool Route(const uint8_t vk, const bool down, const uint8_t level) {
        return Router::Key(vk, down, IsMouseButton(vk), level);
    }

    void Phys(const uint8_t vk, const bool down) {
        if (!Route(vk, down, 0)) {
            App(vk, down);
        }
    }

    void Tap(const uint8_t vk) {
        Phys(vk, true);
        Phys(vk, false);
    }

    Verdict ProbeKey(const KeyEvent& event) {
        char text[8];
        std::snprintf(text, sizeof text, "%s%02X ", event.Down ? "+" : "-", event.Vk);
        _seen += text;
        return event.Down && event.Vk == _eat ? Verdict::Consume : Verdict::Next;
    }

    /// Without the guard taps beside a lift or a restore.
    std::string Log() {
        constexpr std::string_view tap = "+E8 -E8 ";
        std::string log = _log;
        for (size_t at; (at = log.find(tap)) != std::string::npos;) {
            log.erase(at, tap.size());
        }
        return log;
    }

    void Setup(const std::vector<KeyRemap>& rules) {
        _state.Install(RemapTable::Build(rules));
        Router::Enable(_remap, WantKeys | WantButtons);
        Router::Enable(_probe, WantKeys | WantButtons);
        _down.reset();
        _log.clear();
        _seen.clear();
        _eat = 0;
        _unbalanced = _repeats = 0;
    }

    bool Clean(const char* name) {
        const bool clean = _down.none() && !_unbalanced;
        Check(clean, name);
        return clean;
    }

    void SharedTargetStaysDown() {
        Setup({{.From = "F1", .To = "CTRL"}, {.From = "F2", .To = "CTRL"}});
        Phys(VK_F1, true);
        Phys(VK_F2, true);
        Phys(VK_F1, false);
        Check(_down[Ctrl], "a target stays down while another source still holds it");
        Phys(VK_F2, false);
        Check(Log() == "+A2 -A2 " && Clean("each target edge goes out once"), "and goes up with the last");
    }

    void PhysicalAndSourceShareATarget() {
        Setup({{.From = "F1", .To = "CTRL"}});
        Phys(Ctrl, true);
        Phys(VK_F1, true);
        Phys(VK_F1, false);
        Check(_down[Ctrl], "the source lets go of a Ctrl the keyboard still holds");
        Phys(Ctrl, false);
        Check(Log() == "+A2 -A2 ", "Ctrl goes down and up once");

        Setup({{.From = "F1", .To = "CTRL"}});
        Phys(VK_F1, true);
        Phys(Ctrl, true);
        Phys(VK_F1, false);
        Check(_down[Ctrl], "a Ctrl pressed under the source stays down after it");
        Phys(Ctrl, false);
        Check(Log() == "+A2 -A2 " && Clean("and its release ends it"), "the app sees one Ctrl");

        Setup({{.From = "F1", .To = "CTRL"}});
        Phys(VK_F1, true);
        Phys(Ctrl, true);
        Phys(Ctrl, false);
        Check(_down[Ctrl], "the keyboard letting go keeps the source's Ctrl");
        Phys(VK_F1, false);
        Check(Log() == "+A2 -A2 " && Clean("until the source lets go"), "the app sees one Ctrl");
    }

    void MouseTargetOverlap() {
        Setup({{.From = "F1", .To = "MouseMiddle"}});
        Phys(VK_F1, true);
        Phys(Middle, true);
        Phys(VK_F1, false);
        Check(_down[Middle], "a physical click under a sent one keeps the button down");
        Phys(Middle, false);
        Check(Log() == "+04 -04 " && Clean("with one down and one up"), "the app sees one click");
    }

    void KeysComeBackInAnyOrder() {
        Setup({{.From = "LWin + E", .To = "F5"}});
        Phys('A', true);
        Phys(Win, true);
        Phys('A', false);
        Phys('E', true);
        Check(_down[VK_F5] && !_down[Win], "the combination matches once an older key is gone");
        Phys('E', false);
        Check(!_down[VK_F5] && _down[Win], "and Win comes back with the target's release");
        Phys(Win, false);
        Check(Log() == "+41 +5B -41 -5B +74 -74 +5B -5B " && Clean("balanced"), "in that order");

        Setup({{.From = "LWin + E", .To = "F5"}});
        Phys(Win, true);
        Phys('E', true);
        Phys('A', true);
        Phys('B', true);
        Phys('A', false);
        Phys('B', false);
        Phys('E', false);
        Check(_down[Win], "Win is given back after keys were released in another order");
        Phys(Win, false);
        Clean("and ends balanced");
    }

    void LiftedKeyDoesNotRepeat() {
        Setup({{.From = "A + MouseX1", .To = "F5"}});
        Phys('A', true);
        Phys(X1, true);
        Phys('A', true);
        Phys('A', true);
        Check(!_down['A'] && _down[VK_F5], "the repeats of a lifted key never reach the app");
        Phys(X1, false);
        Check(_down['A'] && !_down[VK_F5], "it comes back with the target's release");
        Phys('A', true);
        Phys('A', false);
        Check(Log() == "+41 -41 +74 -74 +41 +41 -41 " && Clean("balanced"), "and repeats again");
    }

    void GuardTapPrecedesALift() {
        Setup({{.From = "CTRL + H", .To = "F5"}});
        Phys(Ctrl, true);
        Phys('H', true);
        Phys('H', false);
        Check(_log == "+A2 +E8 -E8 -A2 +74 -74 +A2 +E8 -E8 ", "a tap of the unassigned key sits beside the lift and the restore");
        Phys(Ctrl, false);
        Clean("balanced");
    }

    void ResetGivesTheKeyboardBack() {
        Setup({{.From = "CTRL + H", .To = "F5"}});
        Phys(Ctrl, true);
        Phys('H', true);
        Router::Reset();
        Check(_down[Ctrl] && !_down[VK_F5], "a reset gives back a lifted Ctrl and lets go of the target");
        Phys('H', false);
        Phys(Ctrl, false);
        Check(_down.none(), "nothing stays down");

        Setup({{.From = "F1", .To = "CTRL + C"}});
        Phys(VK_F1, true);
        Router::Reset();
        Check(_down.none(), "a reset with a source held leaves nothing down");
        Phys(VK_F1, false);

        Setup({{.From = "F1", .To = "CTRL"}});
        Phys(VK_F1, true);
        _state.Install(RemapTable::Build(std::vector<KeyRemap>{}));
        Check(_down.none(), "a new table lets go of what the old one held");
        Phys(VK_F1, false);
    }

    void RepeatsFollowTheTarget() {
        Setup({{.From = "Q", .To = "W"}, {.From = "F1", .To = "MouseMiddle"}});
        Phys('Q', true);
        Phys('Q', true);
        Phys('Q', false);
        Check(Log() == "+57 +57 -57 ", "a key's repeats send the target's last key");
        _log.clear();
        Phys(VK_F1, true);
        Phys(VK_F1, true);
        Phys(VK_F1, false);
        Check(Log() == "+04 -04 " && _repeats == 1, "a click is sent once");
    }

    void KeyAloneGoesWithHeldKeys() {
        Setup({{.From = "H", .To = "J"}});
        Phys(Ctrl, true);
        Tap('H');
        Phys(Ctrl, false);
        Check(Log() == "+A2 +4A -4A -A2 " && Clean("balanced"), "a key alone fires under held keys");
    }

    void ManyHeldKeysDoNotOverflow() {
        Setup({{.From = "F1", .To = "X"}, {.From = "CTRL + F2", .To = "Y"}});
        for (uint8_t key = 'A'; key < 'J'; ++key) {
            Phys(key, true);
        }
        Tap(VK_F1);
        Check(_log.find("+58 -58") != std::string::npos, "a key alone still fires with more keys held than a chord holds");
        for (uint8_t key = 'J'; key-- > 'A';) {
            Phys(key, false);
        }
        Clean("and everything is released");
    }

    void PlainClicksPassThrough() {
        Setup({{.From = "MouseX1", .To = "F5"}});
        Tap(VK_LBUTTON);
        Tap(VK_RBUTTON);
        Check(Log() == "+01 -01 +02 -02 " && Clean("balanced"), "plain clicks go to the app untouched");
    }

    void DownstreamStageSeesTargets() {
        Setup({{.From = "CapsLock", .To = "CTRL"}});
        _eat = Ctrl;
        Phys(VK_CAPITAL, true);
        Phys(VK_CAPITAL, false);
        Check(_seen == "+A2 -A2 " && _log.empty(), "a stage after remap eats the target and its release, the app sees none");
        Phys(VK_CAPITAL, true);
        Phys(VK_CAPITAL, false);
        Check(_seen == "+A2 -A2 +A2 -A2 " && _log.empty(), "and again: its claim ended with the release");
    }

    void SentKeysAreNotRemappedAgain() {
        Setup({{.From = "Q", .To = "W"}, {.From = "W", .To = "E"}});
        Tap('Q');
        Check(Log() == "+57 -57 ", "what a rule sends is not remapped again");
    }

    int Run() {
        SharedTargetStaysDown();
        PhysicalAndSourceShareATarget();
        MouseTargetOverlap();
        KeysComeBackInAnyOrder();
        LiftedKeyDoesNotRepeat();
        GuardTapPrecedesALift();
        ResetGivesTheKeyboardBack();
        RepeatsFollowTheTarget();
        KeyAloneGoesWithHeldKeys();
        ManyHeldKeysDoNotOverflow();
        PlainClicksPassThrough();
        DownstreamStageSeesTargets();
        SentKeysAreNotRemappedAgain();
        return Test::Failures;
    }
}

namespace Input {

    INPUT KeyInput(const uint8_t vk, const bool up) {
        INPUT input{.type = INPUT_KEYBOARD};
        input.ki.wVk = vk;
        input.ki.dwFlags = up ? KEYEVENTF_KEYUP : 0;
        return input;
    }

    UINT Send(const std::span<INPUT> inputs, const std::string_view from) {
        const auto level = static_cast<uint8_t>(Router::Find(from) + 1);
        for (const INPUT& input : inputs) {
            const bool down = !(input.ki.dwFlags & KEYEVENTF_KEYUP);
            if (!Route(static_cast<uint8_t>(input.ki.wVk), down, level)) {
                App(static_cast<uint8_t>(input.ki.wVk), down);
            }
        }
        return static_cast<UINT>(inputs.size());
    }
}

int main() {
    Router::Add({.Id = RemapState::StageId, .Order = 100,
                 .OnKey = [](const KeyEvent& event) { return _state.OnKey(event); },
                 .OnReset = [] { _state.Reset(); }});
    Router::Add({.Id = "probe", .Order = 200, .OnKey = &ProbeKey});
    _remap = static_cast<size_t>(Router::Find(RemapState::StageId));
    _probe = static_cast<size_t>(Router::Find("probe"));

    if (Run()) {
        std::printf("%d check(s) failed\n", Test::Failures);
        return 1;
    }
    std::puts("RemapStateTest ok");
    return 0;
}
