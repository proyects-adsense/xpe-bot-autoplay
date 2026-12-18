#include "xpe_internal/prediction_engine.h"

#include "attack_table.h"

#include <cmath>

namespace xpe::internal {

float PredictionEngine::EstimateStartup(int attackId) const {
    const auto& tbl = get_attack_table();
    const auto it = tbl.find(attackId);
    if (it != tbl.end()) return static_cast<float>(it->second.startup_frames);
    return 8.0f;
}

PredictionResult PredictionEngine::Predict(const Actor& enemy, const Actor& you,
                                            float currentTimeMs) const {
    PredictionResult res;
    (void)currentTimeMs;
    (void)you;

    // 1) ¿Está en stun? No puede actuar
    res.enemyIsStunned = (enemy.stunKnown && enemy.stun > 0);
    if (res.enemyIsStunned) {
        res.source = "stun";
        return res;
    }

    // 2) ¿En dodge lock? No puede esquivar
    res.enemyIsInDodgeLock = (enemy.dodgeLockKnown && enemy.dodgeLockTimer > 0);

    // 3) Puede esquivar según estado conocido
    if (enemy.dodgeAvailableKnown) {
        res.enemyCanDodge = (enemy.dodgeAvailable > 0) && !res.enemyIsInDodgeLock;
    } else {
        // Sin info explícita: asumimos que puede esquivar (fail-safe)
        res.enemyCanDodge = !res.enemyIsInDodgeLock;
    }

    // 4) Predicción por InputController (intención cruda)
    if (enemy.input.hasIntent && enemy.input.urgency > 0.5f) {
        res.enemyWillAttack = true;
        res.attackIsImminent = true;
        res.timeToHitMs = 33.0f;  // ~2 frames a 60fps
        res.source = "input-controller";
        return res;
    }

    // 5) Predicción por estado actual (ya está atacando)
    if (enemy.attackingKnown && enemy.attacking &&
        enemy.attackIdKnown && enemy.attackFrameKnown) {
        res.enemyWillAttack = true;
        const float startup = EstimateStartup(enemy.attackId);
        const float framesToHit = startup - static_cast<float>(enemy.attackFrame);
        res.timeToHitMs = framesToHit * 16.67f;
        res.attackIsImminent = (framesToHit <= 2.0f);
        res.predictedAttackId = enemy.attackId;
        res.source = "attack-frame";
        return res;
    }

    // 6) Enemigo airborne + con saltos + nosotros debajo → down air probable
    if (enemy.airborneKnown && enemy.airborne > 0 &&
        enemy.jumpsRemainingKnown && enemy.jumpsRemaining > 0 &&
        you.position.y < enemy.position.y - 50.0) {
        res.enemyWillAttack = true;
        res.attackIsImminent = false;
        res.timeToHitMs = 150.0f;
        res.source = "aerial-prediction";
        return res;
    }

    return res;
}

}  // namespace xpe::internal
