#pragma once

#include <memory>

#include "UserRules.hpp"

struct AppConfig;
class Feedback;

/// The words the user taught autocorrect: the config holds them, the input thread a snapshot.
namespace Learning {

    void Register(AppConfig& config, Feedback& feedback);

    /// Any thread: the words a verdict is decided with.
    std::shared_ptr<const UserRules::Compiled> Current();

    /// Input thread: saves on the UI thread. A rule that clashes with one the user has is dropped and told.
    void Teach(WordRule rule);
}
