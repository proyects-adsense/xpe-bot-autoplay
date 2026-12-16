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

    // Diagnostics — read-only access to adaptive state (UI + telemetry)
    std::uint32_t OpponentAttackCount() const;
    std::uint32_t OpponentDodgeCount() const;
    std::uint32_t OpponentJumpCount() const;
    std::uint32_t OurDeaths() const;
    std::uint32_t EnemyDeaths() const;
    float CurrentAggression() const;
    double AverageDistance() const;

private:
    struct Memory {
        std::uint64_t framesTracked = 0;
        std::uint32_t opponentAttacks = 0;
        std::uint32_t opponentDodges = 0;
        std::uint32_t opponentJumps = 0;
        std::uint32_t ourDeaths = 0;
        std::uint32_t enemyDeaths = 0;
        double averageDistance = 0.0;
        double minDistance = 1e9;
        double maxDistance = 0.0;
        std::uint64_t lastOpponentAttackMs = 0;
        std::uint64_t lastOpponentDodgeMs = 0;
        std::uint64_t lastOpponentJumpMs = 0;
        std::uint64_t lastEnemyStunMs = 0;
        std::uint64_t lastUpdateMs = 0;
        std::uint64_t windowStartMs = 0;
        std::uint32_t recentAttacksWindow = 0;
        int lastOurStocks = 3;
        int lastEnemyStocks = 3;
        bool wasRuntimeValid = false;
        std::uint64_t invalidSinceMs = 0;
        float cachedAggression = 0.5f;
    };

    void UpdateMemory(const RuntimeSnapshot& snapshot) const;
    float ComputeAggression(const RuntimeSnapshot& snapshot,
                            const UiConfig& config) const;

    CombatAction PriorityPassive(const CombatReport& report,
                                 const RuntimeSnapshot& snapshot) const;
    CombatAction PriorityAggressive(const CombatReport& report,
                                    const RuntimeSnapshot& snapshot) const;
    CombatAction PriorityBalanced(const CombatReport& report,
                                  const RuntimeSnapshot& snapshot) const;
    CombatAction PriorityAdaptive(const CombatReport& report,
                                  const RuntimeSnapshot& snapshot,
                                  float aggression) const;

    bool CanEmitInput(const RuntimeSnapshot& snapshot,
                      const UiConfig& config,
                      const CombatReport& report) const;

    CombatAction ChoosePositionalAttack(const RuntimeSnapshot& snapshot) const;
    void AttachScoreAndReason(CombatReport& report,
                              const RuntimeSnapshot& snapshot) const;

    ComboEngine combo_{};
    CounterEngine counter_{};
    MobilityEngine mobility_{};
    OffstageEngine offstage_{};
    mutable Memory memory_{};
};

}  // namespace xpe::internal
