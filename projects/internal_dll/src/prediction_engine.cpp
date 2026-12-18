#include "xpe_internal/prediction_engine.h"
#include <cmath>

namespace xpe::internal {

float PredictionEngine::EstimateStartup(int attackId) const {
    const auto& tbl = get_attack_table();
    auto it = tbl.find(attackId);
    if (it != tbl.end()) return static_cast<float>(it->second.startup_frames);
    return 8.0f; // Fallback conservador
}

PredictionResult PredictionEngine::Predict(const Actor& enemy, const Actor& you, float currentTimeMs) const {
    PredictionResult res;

    // 1. ¿Está el enemigo en stun? (No puede actuar)
    res.enemyIsStunned = (enemy.stunKnown && enemy.stun > 0);
    if (res.enemyIsStunned) return res;

    // 2. ¿Está en dodge lock? (No puede esquivar)
    res.enemyIsInDodgeLock = (enemy.dodgeLockKnown && enemy.dodgeLockTimer > 0);
    res.enemyCanDodge = enemy.dodgeAvailableKnown && (enemy.dodgeAvailable > 0) && !res.enemyIsInDodgeLock;

    // 3. Predicción basada en InputController (Intención cruda)
    // Si el enemigo tiene una máscara de ataque pulsada, está a punto de atacar
    if (enemy.input.hasIntent && enemy.input.urgency > 0.5f) {
        res.enemyWillAttack = true;
        res.attackIsImminent = true; // Ya está pulsando, el ataque sale en 1-2 frames
        res.timeToHitMs = 2 * 16.67f; // ~33ms
        // Intentar inferir el ataque por posición/facing (heurística)
        res.predictedAttackId = 20; // Placeholder: Side Light
    }

    // 4. Predicción basada en estado actual (Si ya está atacando)
    if (enemy.attackingKnown && enemy.attacking && enemy.attackIdKnown && enemy.attackFrameKnown) {
        res.enemyWillAttack = true;
        float startup = EstimateStartup(enemy.attackId);
        float framesToHit = startup - enemy.attackFrame;
        res.timeToHitMs = framesToHit * 16.67f;
        res.attackIsImminent = (framesToHit <= 2.0f);
        res.predictedAttackId = enemy.attackId;
    }

    // 5. Si el enemigo está en el aire y tiene saltos, puede hacer un ataque aéreo
    if (enemy.airborneKnown && enemy.airborne > 0 && enemy.jumpsRemainingKnown && enemy.jumpsRemaining > 0) {
        // Si estamos debajo de él, podría hacer un Down Air
        if (you.position.y < enemy.position.y - 50) {
            res.enemyWillAttack = true;
            res.attackIsImminent = true; // Puede caer y atacar rápido
            res.timeToHitMs = 100.0f; // Aprox
            res.predictedAttackId = 13; // BaseAirDown (ejemplo)
        }
    }

    return res;
}

}  // namespace xpe::internal
