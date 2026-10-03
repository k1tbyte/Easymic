#pragma once

#include "AppConfig.hpp"

class Feedback;

namespace Bindings {

    /// Registers every configured binding that can be registered and publishes the result. One that
    /// cannot (bad combination, unknown action or verb, a verb that declines its arguments) stays in the config
    /// and never fires.
    void Apply(const AppConfig& config, Feedback& feedback);
}
