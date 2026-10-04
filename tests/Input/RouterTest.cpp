#include <cstdio>
#include <string>
#include <vector>

#include "../Check.hpp"
#include "Input/Hold.hpp"
#include "Input/Router.hpp"

using namespace Input;
using Test::Check;

namespace {

    struct Probe {
        char Name;
        Verdict Answer = Verdict::Next;
        int Resets = 0;
        HoldId LastHold = 0;
        void (*During)(const KeyEvent&) = nullptr;
        void (*DuringReset)() = nullptr;
    };

    Probe _a{'a'}, _b{'b'}, _c{'c'};
    std::string _trace;

    template <Probe& P>
    Verdict _onKey(const KeyEvent& event) {
        _trace += _trace.empty() ? "" : " ";
        _trace += P.Name;
        _trace += event.Down ? (event.Repeat ? '*' : '+') : '-';
        _trace += static_cast<char>(event.Vk);
        if (P.During) {
            P.During(event);
        }
        return P.Answer;
    }

    template <Probe& P>
    void _onReset() {
        ++P.Resets;
        if (P.DuringReset) {
            P.DuringReset();
        }
    }

    template <Probe& P>
    void _onHold(const HoldId id) { P.LastHold = id; }

    constexpr uint8_t A = 'A', B = 'B', Button = VK_LBUTTON;
    size_t a, b, c;

    bool Press(const uint8_t vk, const uint8_t level = 0) { return Router::Key(vk, true, false, level); }
    bool Release(const uint8_t vk, const uint8_t level = 0) { return Router::Key(vk, false, false, level); }

    void Fresh() {
        for (const size_t stage : {a, b, c}) {
            Router::Enable(stage, WantKeys);
        }
        Router::Reset();
        for (Probe* probe : {&_a, &_b, &_c}) {
            probe->Answer = Verdict::Next;
            probe->During = nullptr;
        }
        _trace.clear();
    }

    void PassesThroughEveryStage() {
        Fresh();
        Check(!Press(A) && !Release(A), "an unanswered event is delivered");
        Check(_trace == "a+A b+A c+A a-A b-A c-A", "every stage sees the down and the up, in order");
    }

    void RepeatIsFlagged() {
        Fresh();
        Press(A);
        Press(A);
        Release(A);
        Check(_trace == "a+A b+A c+A a*A b*A c*A a-A b-A c-A", "a second down is a repeat");
    }

    void ConsumeOwnsRepeatsAndUp() {
        Fresh();
        _b.Answer = Verdict::Consume;
        Check(Press(A), "a consumed down is swallowed");
        _b.Answer = Verdict::Next;
        Check(Press(A) && Release(A), "its repeat and up are swallowed whatever the owner answers");
        Check(_trace == "a+A b+A a*A b*A a-A b-A", "the repeat and the up stop at the owner");
        _trace.clear();
        Check(!Press(A), "ownership ends with the up");
        Check(_trace == "a+A b+A c+A", "and the next press is nobody's repeat");
        Release(A);
    }

    void DeliverStopsThePipeline() {
        Fresh();
        _a.Answer = Verdict::Deliver;
        Check(!Press(A), "a delivered down goes to the app");
        _a.Answer = Verdict::Next;
        Release(A);
        Check(_trace == "a+A a-A", "later stages see neither the down nor its up");
    }

    void NoUpWithoutItsDown() {
        Fresh();
        Router::Disable(b);
        Press(A);
        const int resets = _b.Resets;
        Router::Enable(b, WantKeys);
        Check(_b.Resets == resets + 1, "enabling starts the stage over");
        Release(A);
        Check(_trace == "a+A c+A a-A c-A", "a stage enabled mid-press never gets the up");
    }

    void ConsumingAnUpIsIgnored() {
        Fresh();
        Press(A);
        _b.Answer = Verdict::Consume;
        Check(!Release(A), "an up nobody owns is never swallowed");
        Check(_trace == "a+A b+A c+A a-A b-A c-A", "and the stages after still see it");
    }

    void SuppressDropsOneEvent() {
        Fresh();
        _b.Answer = Verdict::Suppress;
        Check(Press(A), "a suppressed down is swallowed");
        Check(_trace == "a+A b+A", "the stages after it never see it");
        _b.Answer = Verdict::Next;
        Check(!Release(A), "it claims nothing: the up goes to the app");

        Fresh();
        Press(A);
        _b.Answer = Verdict::Suppress;
        Check(Release(A), "a suppressed up is swallowed, which a consumed one is not");
        Check(_trace == "a+A b+A c+A a-A b-A", "and stops at the stage");
    }

    void WantsFilterTheKind() {
        Fresh();
        Router::Enable(b, WantButtons);
        Router::Key(Button, true, true, 0);
        Router::Key(Button, false, true, 0);
        Press(A);
        Release(A);
        Check(_trace == "b+\x01 b-\x01 a+A c+A a-A c-A", "a stage sees only what it asked for");
    }

    void LevelsSkipTheSender() {
        Fresh();
        Check(!Press(A, 2) && !Release(A, 2), "sent input is delivered");
        Check(_trace == "c+A c-A", "input sent by b is seen only after b");
        _trace.clear();
        Check(!Press(A, 3) && !Press(A, 200), "input sent past every stage goes straight through");
        Check(_trace.empty(), "and no stage sees it");
    }

    void OwnershipIsPerLevel() {
        Fresh();
        _a.Answer = Verdict::Consume;
        Press(A);
        _a.Answer = Verdict::Next;
        Check(!Press(A, 1), "the key a sends back is not a repeat of the one it ate");
        Release(A, 1);
        Check(Release(A), "the eaten key's up is still swallowed");
        Check(_trace == "a+A b+A c+A b-A c-A a-A", "each level keeps its own owner");
    }

    void DisabledOwnerStillSwallows() {
        Fresh();
        _b.Answer = Verdict::Consume;
        Press(A);
        Router::Disable(b);
        Check(Release(A), "the app never saw the down, so the up stays eaten");
        Check(_trace == "a+A b+A a-A", "a disabled owner is not called, the stage before it still is");
    }

    void ResetForgetsEverything() {
        Fresh();
        _b.Answer = Verdict::Consume;
        Press(A);
        const int resets = _a.Resets;
        Router::Disable(c);
        Router::Reset();
        Check(_a.Resets == resets + 1, "a reset tells every enabled stage");
        Check(!Release(A), "nothing is owned after a reset");
        Check(_trace == "a+A b+A", "and nobody saw a down since, so nobody gets the up");
    }

    void ResetKeepsOwnersWhileStagesReset() {
        Fresh();
        _c.Answer = Verdict::Consume;
        Router::Key(B, true, false, 1);
        _c.Answer = Verdict::Next;
        static bool swallowed;
        swallowed = false;
        _a.DuringReset = [] { swallowed = Router::Key(B, false, false, 1); };
        Router::Reset();
        _a.DuringReset = nullptr;
        Check(swallowed, "what a stage sends while resetting still meets the stage that ate its down");
        Check(!Router::Key(B, false, false, 1), "and the claim is gone after the reset");
    }

    void SendReentersInsideTheSender() {
        Fresh();
        _a.Answer = Verdict::Consume;
        _a.During = [](const KeyEvent& event) {
            if (event.Vk == A && event.Down && !event.Repeat) {
                Router::Key(B, true, false, 1);
                Router::Key(B, false, false, 1);
            }
        };
        Check(Press(A), "the sender's own verdict still holds");
        Check(_trace == "a+A b+B c+B b-B c-B", "what a sends walks the later stages before a returns");
        _a.During = nullptr;
        Release(A);
    }

    void NeededIsTheUnion() {
        Fresh();
        Router::Disable(a);
        Router::Enable(b, WantButtons);
        Check(Router::Needed() == (WantKeys | WantButtons), "keys from c, buttons from b");
        Router::Disable(b);
        Router::Disable(c);
        Check(Router::Needed() == 0, "nothing enabled wants nothing");
    }

    void ConsumedRepeatOfADeliveredDownLeavesTheUp() {
        Fresh();
        Router::Disable(b);
        Check(!Press(A), "the app sees the down before the stage is on");
        _b.Answer = Verdict::Consume;
        Router::Enable(b, WantKeys);
        Check(Press(A), "the repeat is swallowed");
        Check(Press(A), "and every repeat after it");
        Check(!Release(A), "but the up reaches the app, or the key would stay down");
        _b.Answer = Verdict::Next;
        Check(!Press(A) && !Release(A), "and nothing is owned afterwards");
    }

    void ResetKeepsWhatTheAppSaw() {
        Fresh();
        Check(!Press(A), "the app sees the down");
        Router::Reset();
        _b.Answer = Verdict::Consume;
        Check(Press(A), "the repeat after the reset is swallowed");
        _b.Answer = Verdict::Next;
        Check(!Release(A), "and the up reaches the app");
        Check(_trace == "a+A b+A c+A a+A b+A a-A b-A", "the stage that consumed still gets its up");
    }

    void SentBackKeyDoesNotHideTheEatenOne() {
        Fresh();
        _a.Answer = Verdict::Consume;
        _a.During = [](const KeyEvent& event) {
            if (event.Down && !event.Repeat) {
                Check(!Router::Key(A, true, false, 1), "the key a sends back is delivered");
            }
        };
        Check(Press(A), "the eaten key is swallowed");
        _a.During = nullptr;
        Check(Release(A), "and its up still is, as the app never saw its down");
        Router::Key(A, false, false, 1);
    }

    void HoldReachesEnabledStages() {
        Fresh();
        Router::Disable(b);
        Router::NotifyHold(7);
        Check(_a.LastHold == 7 && _b.LastHold == 0 && _c.LastHold == 7, "only enabled stages hear of a hold");
    }

    INPUT Ev(const char vk) {
        INPUT input{.type = INPUT_KEYBOARD};
        input.ki.wVk = static_cast<WORD>(vk);
        return input;
    }

    std::string Keys(const std::vector<INPUT>& inputs) {
        std::string keys;
        for (const INPUT& input : inputs) {
            keys += static_cast<char>(input.ki.wVk);
        }
        return keys;
    }

    /// Everything due, as it goes out, each event coming back through the hook at once.
    std::string Drain() {
        std::string sent;
        std::vector<INPUT> out;
        while (Hold::Outgoing(out)) {
            sent += Keys(out);
            for (size_t i = 0; i < out.size(); ++i) {
                Hold::Arrived();
            }
        }
        return sent;
    }

    void TypingThroughAHold() {
        const HoldId id = Hold::Begin(0);
        Check(id != 0 && Hold::Active(), "a hold starts");
        Check(Hold::Begin(0) == 0, "one hold at a time");
        for (const char key : std::string{"abc"}) {
            Hold::Take(Ev(key), 0);
        }
        std::vector<INPUT> out;
        Check(!Hold::Outgoing(out), "nothing goes out before the edit");

        const INPUT edit[] = {Ev('X'), Ev('Y')};
        Check(Hold::Commit(id, edit, 10), "the pending hold takes its edit");
        Check(Hold::Outgoing(out) && Keys(out) == "XYabc", "the edit goes out ahead of what was held");
        Hold::Take(Ev('d'), 10);
        Check(!Hold::Outgoing(out), "typing while the batch is in flight is held");
        for (int i = 0; i < 4; ++i) {
            Hold::Arrived();
        }
        Check(Hold::Active(), "the hold stays up while one event is still out");
        Hold::Take(Ev('e'), 10);
        Hold::Arrived();
        Check(Drain() == "de", "what arrived meanwhile follows the batch, in order");
        Check(!Hold::Active(), "the hold ends once everything came back");
        Check(!Hold::Commit(id, edit, 20), "a late commit does nothing");
    }

    void TimeoutReplaysWithoutEdit() {
        const HoldId id = Hold::Begin(1000);
        Hold::Take(Ev('a'), 1000);
        Hold::Tick(1000 + Hold::TimeoutMs - 1);
        std::vector<INPUT> out;
        Check(!Hold::Outgoing(out), "a hold within its time waits");
        Hold::Tick(1000 + Hold::TimeoutMs);
        const INPUT edit[] = {Ev('X')};
        Check(!Hold::Commit(id, edit, 1200), "an expired hold takes no edit");
        Check(Drain() == "a" && !Hold::Active(), "it replays what it held and ends");
    }

    void LateCommitWithoutTick() {
        const HoldId id = Hold::Begin(0);
        Hold::Take(Ev('a'), 0);
        const INPUT edit[] = {Ev('X')};
        Check(!Hold::Commit(id, edit, Hold::TimeoutMs), "a commit past the deadline is refused, no Tick needed");
        Check(Drain() == "a" && !Hold::Active(), "and what was held goes out without the edit");
    }

    void LateArrivalEndsTheHold() {
        const HoldId id = Hold::Begin(0);
        Hold::Take(Ev('a'), 0);
        Hold::Take(Ev('b'), Hold::TimeoutMs);
        const INPUT edit[] = {Ev('X')};
        Check(!Hold::Commit(id, edit, Hold::TimeoutMs), "an event past the deadline expires the hold");
        Check(Drain() == "ab" && !Hold::Active(), "and goes out behind what was held, without the edit");
    }

    void FullRingGoesOut() {
        const HoldId id = Hold::Begin(0);
        std::string typed;
        for (size_t i = 0; i < Hold::Capacity; ++i) {
            typed += static_cast<char>('0' + i % 10);
            Hold::Take(Ev(typed.back()), 0);
        }
        Check(!Hold::Commit(id, {}, 0), "a full ring expires the hold");
        Check(Drain() == typed && !Hold::Active(), "and goes out whole");
    }

    void FullRingGoesOutWhileInFlight() {
        const INPUT edit[] = {Ev('X')};
        Hold::Commit(Hold::Begin(0), edit, 0);
        std::vector<INPUT> out;
        Hold::Outgoing(out);
        for (size_t i = 0; i < Hold::Capacity; ++i) {
            Hold::Take(Ev('a'), 0);
        }
        Check(Hold::Outgoing(out) && out.size() == Hold::Capacity, "a full ring does not wait for the batch");
        for (size_t i = 0; i <= Hold::Capacity; ++i) {
            Hold::Arrived();
        }
        Check(!Hold::Active(), "and the hold ends when both came back");
    }

    void UnsentIsNotWaitedFor() {
        const HoldId id = Hold::Begin(0);
        Hold::Take(Ev('a'), 0);
        Hold::Commit(id, {}, 0);
        std::vector<INPUT> out;
        Hold::Outgoing(out);
        Hold::Unsent(out.size());
        Check(!Hold::Active(), "what SendInput refused never comes back");
    }

    void StuckEventsAreGivenUp() {
        const INPUT edit[] = {Ev('X')};
        Hold::Commit(Hold::Begin(0), edit, 0);
        std::vector<INPUT> out;
        Hold::Outgoing(out);
        Hold::Take(Ev('b'), 0);
        Hold::Tick(Hold::TimeoutMs - 1);
        Check(!Hold::Outgoing(out), "an event still out is waited for");
        Hold::Tick(Hold::TimeoutMs);
        Check(Drain() == "b" && !Hold::Active(), "until the timeout, then what is held goes out");
    }

    void FlushSendsWhatIsHeld() {
        const HoldId id = Hold::Begin(0);
        Hold::Take(Ev('a'), 0);
        Hold::Flush();
        const INPUT edit[] = {Ev('X')};
        Check(!Hold::Commit(id, edit, 0), "a flushed hold takes no edit");
        Check(Drain() == "a" && !Hold::Active(), "what it held goes out");
    }

    void FlushForgetsWhatIsOut() {
        const INPUT edit[] = {Ev('X')};
        Hold::Commit(Hold::Begin(0), edit, 0);
        std::vector<INPUT> out;
        Hold::Outgoing(out);
        Hold::Take(Ev('b'), 0);
        Hold::Flush();
        Check(Hold::Outgoing(out) && Keys(out) == "b", "what is held is due at once, the batch out is not waited for");
        Hold::Unsent(out.size());
        Check(!Hold::Active(), "and once that is sent the hold is over");
    }

} // anonymous namespace

int main() {
    Router::Add({.Id = "c", .Order = 200, .OnKey = &_onKey<_c>, .OnReset = &_onReset<_c>, .OnHold = &_onHold<_c>});
    Router::Add({.Id = "a", .Order = 0, .OnKey = &_onKey<_a>, .OnReset = &_onReset<_a>, .OnHold = &_onHold<_a>});
    Router::Add({.Id = "b", .Order = 100, .OnKey = &_onKey<_b>, .OnReset = &_onReset<_b>, .OnHold = &_onHold<_b>});
    a = Router::Find("a");
    b = Router::Find("b");
    c = Router::Find("c");
    Check(a == 0 && b == 1 && c == 2, "stages sort by Order, not by the order they were added");

    PassesThroughEveryStage();
    RepeatIsFlagged();
    ConsumeOwnsRepeatsAndUp();
    DeliverStopsThePipeline();
    NoUpWithoutItsDown();
    ConsumingAnUpIsIgnored();
    SuppressDropsOneEvent();
    WantsFilterTheKind();
    LevelsSkipTheSender();
    OwnershipIsPerLevel();
    DisabledOwnerStillSwallows();
    ResetForgetsEverything();
    ResetKeepsOwnersWhileStagesReset();
    ConsumedRepeatOfADeliveredDownLeavesTheUp();
    ResetKeepsWhatTheAppSaw();
    SentBackKeyDoesNotHideTheEatenOne();
    SendReentersInsideTheSender();
    NeededIsTheUnion();
    HoldReachesEnabledStages();

    TypingThroughAHold();
    TimeoutReplaysWithoutEdit();
    LateCommitWithoutTick();
    LateArrivalEndsTheHold();
    FullRingGoesOut();
    FullRingGoesOutWhileInFlight();
    UnsentIsNotWaitedFor();
    StuckEventsAreGivenUp();
    FlushSendsWhatIsHeld();
    FlushForgetsWhatIsOut();

    std::printf(Test::Failures ? "%d check(s) failed\n" : "all router and hold checks passed\n", Test::Failures);
    return Test::Failures ? 1 : 0;
}
