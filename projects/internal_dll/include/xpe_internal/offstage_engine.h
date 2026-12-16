#pragma once

#include "combat_types.h"
#include "ui_model.h"

namespace xpe::internal {

class OffstageEngine final {
public:
    OffstageReport Evaluate(const RuntimeSnapshot& snapshot,
                            const UiConfig& config) const;
};

}  // namespace xpe::internal
