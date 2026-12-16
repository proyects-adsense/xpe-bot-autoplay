#include "xpe_internal/offstage_engine.h"

#include <algorithm>
#include <cmath>

namespace xpe::internal {
namespace {

bool ValidLocal(const RuntimeSnapshot& snapshot) {
    return snapshot.processSafe && snapshot.gameFocused &&
           snapshot.runtimeConfirmed && snapshot.haveYou &&
           snapshot.you.valid &&
           std::isfinite(snapshot.you.position.x) &&
           std::isfinite(snapshot.you.position.y);
}

bool HasValidEnemy(const RuntimeSnapshot& snapshot) {
    return snapshot.haveEnemy && snapshot.enemy.valid &&
           std::isfinite(snapshot.enemy.position.x) &&
           std::isfinite(snapshot.enemy.position.y);
}

}  // namespace

OffstageReport OffstageEngine::Evaluate(const RuntimeSnapshot& snapshot,
                                        const UiConfig& config) const {
    OffstageReport result;

    // ---- Gate 0: automation ----
    if (!config.autoPlayEnabled) {
        result.reason = "automation disabled";
        return result;
    }

    // ---- Gate 1: need local actor ----
    if (!ValidLocal(snapshot)) {
        result.reason = "offstage waiting for validated local actor";
        return result;
    }

    // ---- Gate 2: stage geometry required ----
    if (!snapshot.stageGeometryValid) {
        result.reason = "offstage blocked: stage bounds and ledge geometry not validated";
        return result;
    }

    const Actor& you = snapshot.you;
    const bool hasEnemy = HasValidEnemy(snapshot);
    const Actor* enemy = hasEnemy ? &snapshot.enemy : nullptr;

    // ========================================================================
    //  PRIORITY 1: RECOVERY (self offstage)
    // ========================================================================
    bool recoveryEvidenceMissing = false;
    if (config.recoveryAssist) {
        recoveryEvidenceMissing = !you.airborneKnown ||
                                  !you.recoveryOptionsKnown ||
                                  !you.jumpsRemainingKnown;

        if (!recoveryEvidenceMissing && you.airborne) {
            const bool lowRecovery = you.recoveryOptions <= 1;
            const bool noJumps = you.jumpsRemaining <= 0;

            if (lowRecovery || noJumps) {
                result.action = CombatAction::Recover;
                result.eligible = true;
                result.recoveryNeeded = true;  // FIX: critical — sets the flag

                if (you.recoveryOptions <= 0 && you.jumpsRemaining <= 0) {
                    result.score = 0.98f;
                    result.reason = "emergency recovery (no resources)";
                } else if (lowRecovery) {
                    result.score = 0.92f;
                    result.reason = "recovery candidate (low recovery options)";
                } else {
                    result.score = 0.88f;
                    result.reason = "recovery candidate (out of jumps)";
                }
                return result;
            }
        }
    }

    // ========================================================================
    //  PRIORITY 2: EDGE GUARD (enemy offstage)
    // ========================================================================
    if (!config.edgeGuard || config.playstyle == Playstyle::Passive) {
        result.reason = recoveryEvidenceMissing
            ? "recovery blocked: airborne/jumps/recovery options incomplete"
            : "edge-guard disabled by profile or setting";
        return result;
    }

    if (!hasEnemy) {
        result.reason = "edge-guard blocked: no valid enemy";
        return result;
    }

    if (!enemy->airborneKnown || !enemy->recoveryOptionsKnown) {
        result.reason = "edge-guard blocked: opponent recovery state incomplete";
        return result;
    }

    if (!enemy->airborne) {
        result.reason = "enemy not airborne";
        return result;
    }

    // Edge guard opportunity — enemy vulnerable
    const bool enemyLowRecovery = enemy->recoveryOptions <= 1;
    const bool enemyNoJumps = enemy->jumpsRemainingKnown &&
                              enemy->jumpsRemaining <= 0;

    if (enemyLowRecovery || enemyNoJumps) {
        result.action = CombatAction::EdgeGuard;
        result.eligible = true;
        result.edgeGuardOpportunity = true;  // FIX: critical — sets the flag

        float score = 0.70f;
        if (enemyNoJumps && enemyLowRecovery) {
            score = 0.90f;
            result.reason = "edge-guard candidate (enemy no jumps + low recovery)";
        } else if (enemyLowRecovery) {
            score = 0.80f;
            result.reason = "edge-guard candidate (enemy low recovery)";
        } else if (enemyNoJumps) {
            score = 0.75f;
            result.reason = "edge-guard candidate (enemy no jumps)";
        } else {
            result.reason = "edge-guard candidate validated";
        }

        // Aggressive profile goes for deeper edge guard
        if (config.playstyle == Playstyle::Aggressive) {
            score = (std::min)(score + 0.05f, 1.0f);
        }

        result.score = score;
        return result;
    }

    result.reason = "no offstage route has complete position/resource evidence";
    return result;
}

}  // namespace xpe::internal
