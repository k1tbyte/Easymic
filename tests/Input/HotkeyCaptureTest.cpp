#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <optional>
#include <string_view>
#include <vector>

#include "../Check.hpp"
#include "Core/Hotkeys/HotkeyCapture.hpp"
#include "Core/Hotkeys/KeyChord.hpp"
#include "Core/Input/Input.hpp"
#include "Core/Input/Router.hpp"

namespace {

    struct Message {
        HWND Window = nullptr;
        UINT Msg = 0;
        WPARAM WParam = 0;
        LPARAM LParam = 0;
    };

    std::vector<Message> _postedMessages;

    BOOL WINAPI MockPostMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
        _postedMessages.push_back({hwnd, msg, wParam, lParam});
        return TRUE;
    }

} // anonymous namespace

namespace Input {

    void Add(const Stage& stage) {
        Router::Add(stage);
    }

    void Enable(const std::string_view id, const Wants wants) {
        if (const int stage = Router::Find(id); stage >= 0) {
            Router::Enable(static_cast<size_t>(stage), wants);
        }
    }

    void Disable(const std::string_view id) {
        if (const int stage = Router::Find(id); stage >= 0) {
            Router::Disable(static_cast<size_t>(stage));
        }
    }

} // namespace Input

#define PostMessageW MockPostMessage
#include "Core/Hotkeys/HotkeyCapture.cpp"
#undef PostMessageW

using Test::Check;
using namespace Input;

namespace {

    const HWND MockHwnd = reinterpret_cast<HWND>(0x1234);

    void ResetEnv() {
        _postedMessages.clear();
        HotkeyCapture::Cancel();
        Router::Reset();
    }

    bool HasMessage(const UINT msg) {
        return std::ranges::any_of(_postedMessages, [msg](const Message& m) { return m.Msg == msg; });
    }

    size_t CountMessage(const UINT msg) {
        return static_cast<size_t>(std::ranges::count_if(_postedMessages, [msg](const Message& m) { return m.Msg == msg; }));
    }

    bool PressKey(const uint8_t vk) {
        return Router::Key(vk, true, false, 0);
    }

    bool ReleaseKey(const uint8_t vk) {
        return Router::Key(vk, false, false, 0);
    }

    bool PressButton(const uint8_t vk) {
        return Router::Key(vk, true, true, 0);
    }

    bool ReleaseButton(const uint8_t vk) {
        return Router::Key(vk, false, true, 0);
    }

    void TestDefaultLeftRightClickPassThrough() {
        ResetEnv();
        std::optional<std::optional<uint64_t>> doneResult;
        Check(HotkeyCapture::Start(MockHwnd, [&](const std::optional<uint64_t> m) { doneResult = m; }),
              "start default capture");
        Check(HotkeyCapture::IsActive(), "capture active");

        const bool leftDownSwallowed = PressButton(VK_LBUTTON);
        Check(!leftDownSwallowed, "default left down delivered to dialog");
        Check(HotkeyCapture::CapturedMask() == SingleKey(VK_LBUTTON), "preview mask is VK_LBUTTON");
        Check(HasMessage(HotkeyCapture::WM_CAPTURE_PREVIEW), "preview posted on left down");

        const bool leftUpSwallowed = ReleaseButton(VK_LBUTTON);
        Check(!leftUpSwallowed, "default left up delivered to dialog");
        Check(HasMessage(HotkeyCapture::WM_CAPTURE_DONE), "done message posted on left up");

        HotkeyCapture::Finish();
        Check(!HotkeyCapture::IsActive(), "capture inactive after finish");
        Check(doneResult.has_value() && !doneResult->has_value(), "default left click delivers nullopt");

        // Repeat test with right button
        ResetEnv();
        doneResult.reset();
        Check(HotkeyCapture::Start(MockHwnd, [&](const std::optional<uint64_t> m) { doneResult = m; }),
              "start default capture for right click");

        const bool rightDownSwallowed = PressButton(VK_RBUTTON);
        Check(!rightDownSwallowed, "default right down delivered to dialog");
        const bool rightUpSwallowed = ReleaseButton(VK_RBUTTON);
        Check(!rightUpSwallowed, "default right up delivered to dialog");

        HotkeyCapture::Finish();
        Check(doneResult.has_value() && !doneResult->has_value(), "default right click delivers nullopt");
    }

    void TestOptedInLeftRightCaptureConsumed() {
        ResetEnv();
        std::optional<std::optional<uint64_t>> doneResult;
        Check(HotkeyCapture::Start(MockHwnd, [&](const std::optional<uint64_t> m) { doneResult = m; },
                                   {.EscapeClears = false, .PlainClicks = true}),
              "start target capture for left click");

        const bool leftDownSwallowed = PressButton(VK_LBUTTON);
        Check(leftDownSwallowed, "opted-in left down is consumed");
        Check(HotkeyCapture::CapturedMask() == SingleKey(VK_LBUTTON), "preview mask is SingleKey(VK_LBUTTON)");

        const bool leftUpSwallowed = ReleaseButton(VK_LBUTTON);
        Check(leftUpSwallowed, "opted-in left up is consumed");

        HotkeyCapture::Finish();
        Check(doneResult.has_value() && *doneResult == SingleKey(VK_LBUTTON),
              "opted-in left click returns actual VK_LBUTTON mask");

        // Repeat test with right button
        ResetEnv();
        doneResult.reset();
        Check(HotkeyCapture::Start(MockHwnd, [&](const std::optional<uint64_t> m) { doneResult = m; },
                                   {.EscapeClears = false, .PlainClicks = true}),
              "start target capture for right click");

        const bool rightDownSwallowed = PressButton(VK_RBUTTON);
        Check(rightDownSwallowed, "opted-in right down is consumed");

        const bool rightUpSwallowed = ReleaseButton(VK_RBUTTON);
        Check(rightUpSwallowed, "opted-in right up is consumed");

        HotkeyCapture::Finish();
        Check(doneResult.has_value() && *doneResult == SingleKey(VK_RBUTTON),
              "opted-in right click returns actual VK_RBUTTON mask");
    }

    void TestX1ButtonCaptured() {
        ResetEnv();
        std::optional<std::optional<uint64_t>> doneResult;
        Check(HotkeyCapture::Start(MockHwnd, [&](const std::optional<uint64_t> m) { doneResult = m; }),
              "start default capture for X1");

        const bool downSwallowed = PressButton(VK_XBUTTON1);
        Check(downSwallowed, "X1 down is consumed");
        Check(HotkeyCapture::CapturedMask() == SingleKey(VK_XBUTTON1), "preview mask is SingleKey(VK_XBUTTON1)");

        const bool upSwallowed = ReleaseButton(VK_XBUTTON1);
        Check(upSwallowed, "X1 up is consumed");

        HotkeyCapture::Finish();
        Check(doneResult.has_value() && *doneResult == SingleKey(VK_XBUTTON1),
              "X1 returns actual VK_XBUTTON1 mask");
    }

    void TestModifierPlusClick() {
        ResetEnv();
        std::optional<std::optional<uint64_t>> doneResult;
        Check(HotkeyCapture::Start(MockHwnd, [&](const std::optional<uint64_t> m) { doneResult = m; }),
              "start default capture for Ctrl+Click");

        Check(PressKey(VK_LCONTROL), "Ctrl down consumed");
        const uint64_t ctrlBit = Modifiers[0].Bit;
        Check(HotkeyCapture::CapturedMask() == ctrlBit, "captured mask has Ctrl bit");

        // Left click down while Ctrl held is a chord, not a plain click
        Check(PressButton(VK_LBUTTON), "Ctrl+LButton down consumed");
        const uint64_t expectedChord = SingleKey(VK_LBUTTON) | ctrlBit;
        Check(HotkeyCapture::CapturedMask() == expectedChord, "captured Ctrl+LButton chord");

        Check(ReleaseButton(VK_LBUTTON), "LButton up consumed");
        Check(HasMessage(HotkeyCapture::WM_CAPTURE_DONE), "done message posted on button release");

        Check(ReleaseKey(VK_LCONTROL), "Ctrl up consumed");

        HotkeyCapture::Finish();
        Check(doneResult.has_value() && *doneResult == expectedChord,
              "modifier+click returns full chord mask");
    }

    void TestEscapeDefaultVsRemap() {
        ResetEnv();
        std::optional<std::optional<uint64_t>> doneResult;

        // Default: EscapeClears = true -> mask cleared to 0
        Check(HotkeyCapture::Start(MockHwnd, [&](const std::optional<uint64_t> m) { doneResult = m; },
                                   {.EscapeClears = true, .PlainClicks = false}),
              "start default escape capture");
        Check(PressKey(VK_ESCAPE), "Escape down consumed");
        Check(ReleaseKey(VK_ESCAPE), "Escape up consumed");
        HotkeyCapture::Finish();
        Check(doneResult.has_value() && *doneResult == 0, "Escape in default mode clears to 0");

        // Remap: EscapeClears = false -> captures SingleKey(VK_ESCAPE)
        ResetEnv();
        doneResult.reset();
        Check(HotkeyCapture::Start(MockHwnd, [&](const std::optional<uint64_t> m) { doneResult = m; },
                                   {.EscapeClears = false, .PlainClicks = false}),
              "start remap escape capture");
        Check(PressKey(VK_ESCAPE), "Escape down consumed");
        Check(ReleaseKey(VK_ESCAPE), "Escape up consumed");
        HotkeyCapture::Finish();
        Check(doneResult.has_value() && *doneResult == SingleKey(VK_ESCAPE),
              "Escape in remap mode preserves SingleKey(VK_ESCAPE)");
    }

    void TestRepeatedKeyCapture() {
        ResetEnv();
        std::optional<std::optional<uint64_t>> doneResult;
        Check(HotkeyCapture::Start(MockHwnd, [&](const std::optional<uint64_t> m) { doneResult = m; }),
              "start capture for repeated key test");

        // Initial down
        Check(PressKey('A'), "'A' initial down consumed");
        Check(HotkeyCapture::CapturedMask() == SingleKey('A'), "mask is 'A'");
        const size_t previewsBefore = CountMessage(HotkeyCapture::WM_CAPTURE_PREVIEW);

        // Auto-repeat down event: owned by Router, swallowed without re-posting preview
        Check(PressKey('A'), "'A' repeat swallowed by Router");
        Check(CountMessage(HotkeyCapture::WM_CAPTURE_PREVIEW) == previewsBefore,
              "repeat does not post extra preview");
        Check(HotkeyCapture::CapturedMask() == SingleKey('A'), "mask still 'A'");

        Check(ReleaseKey('A'), "'A' up consumed");
        HotkeyCapture::Finish();
        Check(doneResult.has_value() && *doneResult == SingleKey('A'), "'A' captured");

        // Sequential session immediately after
        doneResult.reset();
        Check(HotkeyCapture::Start(MockHwnd, [&](const std::optional<uint64_t> m) { doneResult = m; }),
              "start second capture session");
        Check(PressKey('B'), "'B' down consumed");
        Check(HotkeyCapture::CapturedMask() == SingleKey('B'), "second session has fresh mask 'B'");
        Check(ReleaseKey('B'), "'B' up consumed");
        HotkeyCapture::Finish();
        Check(doneResult.has_value() && *doneResult == SingleKey('B'), "second session captured 'B'");
    }

    void TestCancellationAndStaleDoneHandling() {
        ResetEnv();
        std::optional<std::optional<uint64_t>> doneResult;

        // Cancel before key event
        Check(HotkeyCapture::Start(MockHwnd, [&](const std::optional<uint64_t> m) { doneResult = m; }),
              "start capture");
        Check(HotkeyCapture::IsActive(), "active before cancel");
        HotkeyCapture::Cancel();
        Check(!HotkeyCapture::IsActive(), "inactive after cancel");

        // Events after cancel pass through to system
        Check(!PressKey('A'), "key down after cancel delivered to system");
        Check(!ReleaseKey('A'), "key up after cancel delivered to system");
        Check(!doneResult.has_value(), "done callback not invoked after cancel");

        // Stale WM_CAPTURE_DONE racing with Cancel()
        ResetEnv();
        doneResult.reset();
        Check(HotkeyCapture::Start(MockHwnd, [&](const std::optional<uint64_t> m) { doneResult = m; }),
              "start capture for stale test");
        PressKey('K');
        ReleaseKey('K');
        Check(HasMessage(HotkeyCapture::WM_CAPTURE_DONE), "WM_CAPTURE_DONE posted");

        // Cancel before UI handles WM_CAPTURE_DONE
        HotkeyCapture::Cancel();
        Check(!HotkeyCapture::IsActive(), "cancelled");

        // UI receives stale WM_CAPTURE_DONE and calls Finish()
        HotkeyCapture::Finish();
        Check(!doneResult.has_value(), "stale WM_CAPTURE_DONE does not invoke callback");
    }

    void TestInputOwnership() {
        ResetEnv();
        Check(HotkeyCapture::Start(MockHwnd, [](const std::optional<uint64_t>) {}), "start capture");
        Check(PressKey('Z'), "'Z' down owned and swallowed");
        Check(ReleaseKey('Z'), "'Z' up owned and swallowed");
        HotkeyCapture::Finish();

        // After finish, ownership is reset and keys pass through
        Check(!PressKey('Z'), "ownership cleared after finish; down delivered");
        Check(!ReleaseKey('Z'), "up delivered");
    }

} // anonymous namespace

int main() {
    HotkeyCapture::Register();

    TestDefaultLeftRightClickPassThrough();
    TestOptedInLeftRightCaptureConsumed();
    TestX1ButtonCaptured();
    TestModifierPlusClick();
    TestEscapeDefaultVsRemap();
    TestRepeatedKeyCapture();
    TestCancellationAndStaleDoneHandling();
    TestInputOwnership();

    if (Test::Failures) {
        std::printf("%d checks failed\n", Test::Failures);
        return 1;
    }
    std::puts("All HotkeyCapture tests passed (mocked PostMessage, no window/injection).");
    return 0;
}
