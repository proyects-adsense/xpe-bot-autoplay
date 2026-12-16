#pragma once

#include "combat_types.h"

namespace xpe::internal {

class OffstageEngine final {
public:
    OffstageAssessment Evaluate(const RuntimeSnapshot& snapshot,
                                const UiConfig& config) const;
};

}  // namespace xpe::internal
