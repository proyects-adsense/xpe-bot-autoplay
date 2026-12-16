#pragma once

#include "combat_types.h"

namespace xpe::internal {

class MobilityEngine final {
public:
    MobilityAssessment Evaluate(const RuntimeSnapshot& snapshot,
                                const UiConfig& config) const;
};

}  // namespace xpe::internal
