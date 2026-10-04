#include "Remap.hpp"

#include <span>
#include <utility>

#include "Core/AppConfig.hpp"
#include "Core/Host.hpp"
#include "Core/Lifecycle.hpp"
#include "RemapState.hpp"
#include "Settings/RemapPage.hpp"

namespace {

    const AppConfig* _config = nullptr;
    RemapState _state;

    void _apply(const std::span<const KeyRemap> rules) {
        auto table = RemapTable::Build(rules);
        const bool any = table->Any;
        const Input::Wants wants = Input::WantKeys | (table->Buttons ? Input::WantButtons : 0);
        Input::Post([table = std::move(table)]() mutable { _state.Install(std::move(table)); });
        if (any) {
            Input::Enable(RemapState::StageId, wants);
        } else {
            Input::Disable(RemapState::StageId);
        }
    }

    void _restore() {
#ifndef APP_NO_GLOBAL_HOOKS
        _apply(_config->Remap.Rules);
#endif
    }
}

void Remap::Register(Host& host) {
    _config = &host.Config;
    Input::Add({.Id = RemapState::StageId,
                .Order = 100,
                .OnKey = [](const Input::KeyEvent& event) { return _state.OnKey(event); },
                .OnReset = [] { _state.Reset(); }});
    RemapPage::Register(host.Config);
    Lifecycle::Restore += &_restore;
    Lifecycle::Suspend += [] { _apply({}); };
}
