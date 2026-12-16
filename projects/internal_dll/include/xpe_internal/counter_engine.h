#pragma once

#include "combat_types.h"
#include "ui_model.h"

namespace xpe::internal {

class CounterEngine final {
public:
    CounterAssessment Evaluate(const RuntimeSnapshot& snapshot,
                               const UiConfig& config) const;
};

}  // namespace xpe::internal
