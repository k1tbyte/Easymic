#include "RemapDialog.hpp"

#include <algorithm>
#include <string>
#include <utility>

#include "Core/AppConfig.hpp"
#include "Core/Hotkeys/HotkeyCapture.hpp"
#include "Core/Hotkeys/KeyNames.hpp"
#include "Platform/Str.hpp"
#include "Platform/Windowing/Controls.hpp"
#include "../RemapTable.hpp"
#include "Resources/Resource.h"

namespace {

    /// Posted once the dialog is up: capturing from WM_INITDIALOG would arm the hooks mid-build.
    constexpr UINT WM_AUTOBIND = WM_APP + 2;

    struct State {
        KeyRemap Draft;
        std::span<const Binding> Hotkeys;
        /// The button whose keys are being typed; 0 when none.
        int Capturing = 0;
    };

    std::string& _field(State& state, const int button) {
        return button == IDC_REMAP_FROM ? state.Draft.From : state.Draft.To;
    }

    void _showKeys(HWND dialog, State& state) {
        for (const int button : {IDC_REMAP_FROM, IDC_REMAP_TO}) {
            const std::string& keys = _field(state, button);
            SetDlgItemTextW(dialog, button, keys.empty() ? L"Click to bind" : Str::Utf8ToWide(keys).c_str());
        }
    }

    /// The remap runs before the hotkeys, so a hotkey on the same keys never fires again.
    const wchar_t* _note(const State& state, const uint64_t from) {
        const bool hotkey = std::ranges::any_of(state.Hotkeys, [from](const Binding& binding) {
            return KeyNames::Parse(binding.Trigger.Keys) == from;
        });
        return hotkey ? L"Also a hotkey: that hotkey will no longer fire." : L"";
    }

    void _cancelCapture(HWND dialog, State& state) {
        if (HotkeyCapture::IsActive()) {
            HotkeyCapture::Cancel();
            state.Capturing = 0;
            _showKeys(dialog, state);
        }
    }

    void _capture(HWND dialog, State& state, const int button) {
        _cancelCapture(dialog, state);
        state.Capturing = button;
        SetDlgItemTextW(dialog, IDC_REMAP_NOTE, L"");
        SetDlgItemTextW(dialog, button, L"Press keys or a mouse button...");

        const bool from = button == IDC_REMAP_FROM;
        const auto done = [dialog, &state, button, from](const std::optional<uint64_t> mask) {
            const uint64_t keys = mask.value_or(0);
            const wchar_t* note = L"";
            if (keys && from && !IsTrigger(keys)) {
                note = L"Modifiers together need a key or a button pressed last.";
            } else if (keys) {
                _field(state, button) = KeyNames::Format(keys);
                note = from ? _note(state, keys) : L"";
            }
            SetDlgItemTextW(dialog, IDC_REMAP_NOTE, note);
            state.Capturing = 0;
            _showKeys(dialog, state);
        };
        // ESC is a key to remap like any other; the target also takes a plain click
        if (!HotkeyCapture::Start(dialog, done, {.EscapeClears = false, .PlainClicks = !from})) {
            state.Capturing = 0;
            _showKeys(dialog, state);
        }
    }

    bool _save(HWND dialog, State& state) {
        _cancelCapture(dialog, state);
        if (state.Draft.From.empty() || state.Draft.To.empty()) {
            MessageBoxW(dialog, L"Bind the keys and the keys they send.", L"Key remap", MB_OK | MB_ICONWARNING);
            return false;
        }
        state.Draft.App = Str::WideToUtf8(Controls::Text(GetDlgItem(dialog, IDC_REMAP_APP)));
        return true;
    }

    INT_PTR CALLBACK _proc(HWND dialog, const UINT message, const WPARAM wParam, const LPARAM lParam) {
        auto* state = reinterpret_cast<State*>(GetWindowLongPtrW(dialog, GWLP_USERDATA));
        switch (message) {
            case WM_INITDIALOG: {
                state = reinterpret_cast<State*>(lParam);
                SetWindowLongPtrW(dialog, GWLP_USERDATA, lParam);
                SetDlgItemTextW(dialog, IDC_REMAP_APP, Str::Utf8ToWide(state->Draft.App).c_str());
                SendDlgItemMessageW(dialog, IDC_REMAP_APP, CB_SETCUEBANNER, 0,
                                    reinterpret_cast<LPARAM>(L"e.g. chrome.exe (empty = every app)"));
                _showKeys(dialog, *state);
                if (state->Draft.From.empty()) {
                    PostMessageW(dialog, WM_AUTOBIND, 0, 0);
                } else {
                    SetDlgItemTextW(dialog, IDC_REMAP_NOTE, _note(*state, KeyNames::Parse(state->Draft.From)));
                }
                return TRUE;
            }
            case WM_AUTOBIND:
                _capture(dialog, *state, IDC_REMAP_FROM);
                return TRUE;
            // The hook only says the mask changed: formatting it is the dialog's job
            case HotkeyCapture::WM_CAPTURE_PREVIEW:
                if (state->Capturing) {
                    SetDlgItemTextW(dialog, state->Capturing,
                                    Str::Utf8ToWide(KeyNames::Format(HotkeyCapture::CapturedMask())).c_str());
                }
                return TRUE;
            case HotkeyCapture::WM_CAPTURE_DONE:
                HotkeyCapture::Finish();
                return TRUE;
            case WM_DESTROY:
                HotkeyCapture::Cancel();
                return FALSE;
            case WM_COMMAND:
                switch (LOWORD(wParam)) {
                    case IDC_REMAP_FROM:
                    case IDC_REMAP_TO:
                        _capture(dialog, *state, LOWORD(wParam));
                        return TRUE;
                    case IDC_REMAP_APP:
                        if (HIWORD(wParam) == CBN_DROPDOWN) {
                            _cancelCapture(dialog, *state);
                            Controls::FillAppCombo(GetDlgItem(dialog, IDC_REMAP_APP));
                        }
                        return TRUE;
                    case IDOK:
                        if (_save(dialog, *state)) {
                            EndDialog(dialog, IDOK);
                        }
                        return TRUE;
                    case IDCANCEL:
                        EndDialog(dialog, IDCANCEL);
                        return TRUE;
                }
                break;
        }
        return FALSE;
    }
}

bool RemapDialog::Show(HWND owner, KeyRemap& rule, const std::span<const Binding> hotkeys) {
    State state{.Draft = rule, .Hotkeys = hotkeys};
    if (DialogBoxParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(IDD_REMAP_EDIT), GetAncestor(owner, GA_ROOT),
                        _proc, reinterpret_cast<LPARAM>(&state)) != IDOK) {
        return false;
    }
    rule = std::move(state.Draft);
    return true;
}
