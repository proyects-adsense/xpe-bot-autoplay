#pragma once

#include "combat_types.h"

namespace xpe::internal {

class ComboEngine final {
public:
    ComboAssessment Evaluate(const RuntimeSnapshot& snapshot,
                             const UiConfig& config) const;
};

}  // namespace xpe::internal
