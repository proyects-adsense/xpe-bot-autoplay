#pragma once

#include "combat_types.h"
#include "combo_engine.h"
#include "counter_engine.h"
#include "mobility_engine.h"
#include "offstage_engine.h"
#include "ui_model.h"

#include <cstdint>

namespace xpe::internal {

class CombatEngine final {
public:
    CombatReport Evaluate(const RuntimeSnapshot& snapshot,
                          const UiConfig& config) const;

    void ResetMemory() const;
    float CurrentAggression() const;

private:
    struct Memory {
        std::uint64_t framesTracked = 0;
        std::uint32_t opponentAttacks = 0;
        std::uint32_t opponentDodges = 0;
        std::uint32_t ourDeaths = 0;
        std::uint32_t enemyDeaths = 0;
        double averageDistance = 0.0;
        int lastOurStocks = 3;
        int lastEnemyStocks = 3;
        std::uint64_t lastOpponentAttackMs = 0;
        std::uint64_t lastUpdateMs = 0;
        bool wasRuntimeValid = false;
        std::uint64_t invalidSinceMs = 0;
        float cachedAggression = 0.5f;
    };

    void UpdateMemory(const RuntimeSnapshot& snapshot) const;
    float ComputeAggression(const RuntimeSnapshot& snapshot,
                            const UiConfig& config) const;
    CombatAction PickAction(const CombatReport& report,
                            const RuntimeSnapshot& snapshot,
                            float aggression) const;
    bool CanEmitInput(const RuntimeSnapshot& snapshot,
                      const UiConfig& config,
                      const CombatReport& report) const;

    ComboEngine combo_{};
    CounterEngine counter_{};
    MobilityEngine mobility_{};
    OffstageEngine offstage_{};
    mutable Memory memory_{};
};

}  // namespace xpe::internal
