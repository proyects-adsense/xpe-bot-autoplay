#include "xpe_internal/offstage_engine.h"

#include <cmath>

namespace xpe::internal {
namespace {

bool ValidPair(const RuntimeSnapshot& snapshot) {
    return snapshot.processSafe && snapshot.gameFocused &&
           snapshot.runtimeConfirmed && snapshot.haveYou && snapshot.haveEnemy &&
           snapshot.you.valid && snapshot.enemy.valid &&
           std::isfinite(snapshot.you.position.x) &&
           std::isfinite(snapshot.you.position.y) &&
           std::isfinite(snapshot.enemy.position.x) &&
           std::isfinite(snapshot.enemy.position.y);
}

}  // namespace

OffstageAssessment OffstageEngine::Evaluate(const RuntimeSnapshot& snapshot,
                                            const UiConfig& config) const {
    OffstageAssessment result;
    if (!config.autoPlayEnabled) {
        result.reason = "automation disabled";
        return result;
    }
    if (!ValidPair(snapshot)) {
        result.reason = "offstage waiting for validated focused pair";
        return result;
    }
    if (!snapshot.stageGeometryValid) {
        result.reason = "offstage blocked: stage bounds and ledge geometry are not validated";
        return result;
    }

    const Actor& you = snapshot.you;
    const Actor& enemy = snapshot.enemy;
    bool recoveryEvidenceMissing = false;
    if (config.recoveryAssist) {
        recoveryEvidenceMissing = !you.airborneKnown ||
                                  !you.recoveryOptionsKnown ||
                                  !you.jumpsRemainingKnown;
        if (!recoveryEvidenceMissing && you.airborne &&
            (you.recoveryOptions <= 1 || you.jumpsRemaining <= 0)) {
            result.action = CombatAction::Recover;
            result.eligible = true;
            result.reason = "return-to-stage candidate validated; input remains fail-closed";
            return result;
        }
    }

    if (!config.edgeGuard || config.playstyle == Playstyle::Passive) {
        result.reason = recoveryEvidenceMissing
            ? "recovery blocked: airborne/jumps/recovery options incomplete"
            : "edge-guard disabled by profile or setting";
        return result;
    }
    if (!enemy.airborneKnown || !enemy.recoveryOptionsKnown) {
        result.reason = "edge-guard blocked: opponent recovery state incomplete";
        return result;
    }
    if (enemy.airborne && enemy.recoveryOptions <= 1) {
        result.action = CombatAction::EdgeGuard;
        result.eligible = true;
        result.reason = "edge-guard candidate validated; input remains fail-closed";
        return result;
    }

    result.reason = "no offstage route has complete position/resource evidence";
    return result;
}

}  // namespace xpe::internal
