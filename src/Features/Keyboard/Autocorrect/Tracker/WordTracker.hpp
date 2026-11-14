#pragma once

#include <memory>

#include "Core/Input/Input.hpp"

namespace Autocorrect {
    struct Runtime;
}

namespace Snippets {
    class Compiled;
}

namespace WordTracker {
    void Register();
    /// UI thread: words are tracked with `runtime` (null forgets) and expanded with `snippets`, the stage on while `on`.
    void Use(std::shared_ptr<const Autocorrect::Runtime> runtime, std::shared_ptr<const Snippets::Compiled> snippets,
             bool on);
    /// Edit lane, under the hold. `remember` also teaches the word: always, or never when it undoes a fix.
    void ConvertWord(Input::HoldId id, bool remember);
    void UndoAutoConvert(Input::HoldId id, bool remember);
}
