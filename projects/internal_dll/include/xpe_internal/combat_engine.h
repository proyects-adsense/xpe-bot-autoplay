#pragma once

#include "combat_types.h"
#include "combo_engine.h"
#include "counter_engine.h"
#include "mobility_engine.h"
#include "offstage_engine.h"

namespace xpe::internal {

class CombatEngine final {
public:
    CombatReport Evaluate(const RuntimeSnapshot& snapshot,
                          const UiConfig& config) const;

private:
    ComboEngine combo_{};
    MobilityEngine mobility_{};
    OffstageEngine offstage_{};
    CounterEngine counter_{};
};

}  // namespace xpe::internal
