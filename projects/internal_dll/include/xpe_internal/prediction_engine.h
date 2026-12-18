#pragma once

#include "actor.h"

namespace xpe::internal {

struct PredictionResult {
    bool enemyWillAttack = false;
    bool attackIsImminent = false;
    int predictedAttackId = 0;
    float timeToHitMs = 0.0f;
    bool enemyCanDodge = false;
    bool enemyIsStunned = false;
    bool enemyIsInDodgeLock = false;
    const char* source = "none";
};

class PredictionEngine final {
public:
    PredictionResult Predict(const Actor& enemy, const Actor& you,
                              float currentTimeMs) const;

private:
    float EstimateStartup(int attackId) const;
};

}  // namespace xpe::internal
