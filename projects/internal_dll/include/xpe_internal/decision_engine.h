#pragma once

#include "combat_engine.h"
#include "ui_model.h"

namespace xpe::internal {

class DecisionEngine final {
public:
    DecisionState Evaluate(const RuntimeSnapshot& snapshot, bool botEnabled,
                           const UiConfig& config) const;
    DecisionState Evaluate(const RuntimeSnapshot& snapshot, bool botEnabled) const {
        return Evaluate(snapshot, botEnabled, UiConfig{});
    }

private:
    CombatEngine combat_{};
};

}  // namespace xpe::internal
