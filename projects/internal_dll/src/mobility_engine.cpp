#include "xpe_internal/mobility_engine.h"

#include "attack_table.h"
#include "hitbox_table.h"

#include <algorithm>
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

bool InRange(const AttackBox& box, double dx, double dy) {
    const float lowX = std::min(box.x1, box.x2);
    const float highX = std::max(box.x1, box.x2);
    const float lowY = std::min(box.y1, box.y2);
    const float highY = std::max(box.y1, box.y2);
    return ((dx >= lowX && dx <= highX) ||
            (-dx >= lowX && -dx <= highX)) &&
           dy >= lowY && dy <= highY;
}

}  // namespace

MobilityAssessment MobilityEngine::Evaluate(const RuntimeSnapshot& snapshot,
                                            const UiConfig& config) const {
    MobilityAssessment result;
    if (!config.autoPlayEnabled) {
        result.reason = "automation disabled";
        return result;
    }
    if (!ValidPair(snapshot)) {
        result.reason = "mobility waiting for validated focused pair";
        return result;
    }

    const Actor& you = snapshot.you;
    const double dx = snapshot.enemy.position.x - snapshot.you.position.x;
    const double dy = snapshot.enemy.position.y - snapshot.you.position.y;
    const double distance = std::sqrt(dx * dx + dy * dy);

    // Gravity Cancel requires every resource and timing fact to be live. A
    // boolean such as airborne without a known dodge resource is insufficient.
    // It is a mobility action, so the explicit Auto Dodge policy must be on.
    if (config.autoDodge && you.airborneKnown && you.airborne) {
        if (!you.attackIdKnown || !you.attackFrameKnown) {
            result.reason = "airborne mobility lacks attack_id/frame evidence";
            return result;
        }
        if (!you.dodgeAvailableKnown || you.dodgeAvailable <= 0) {
            result.reason = "gravity cancel blocked: dodge availability unknown or empty";
            return result;
        }

        const auto& attacks = get_attack_table();
        const auto attackIt = attacks.find(you.attackId);
        if (attackIt == attacks.end()) {
            result.reason = "airborne attack_id is absent from attack_table";
            return result;
        }
        const AttackData& attack = attackIt->second;
        if (!attack.is_air) {
            result.reason = "current attack is not an aerial move";
            return result;
        }
        if (you.attackFrame < attack.startup_frames ||
            you.attackFrame > attack.recovery_start) {
            result.reason = "gravity cancel frame is outside the validated startup window";
            return result;
        }
        const auto& hitboxes = get_hitbox_table();
        const auto hitboxIt = hitboxes.find(you.attackId);
        if (hitboxIt == hitboxes.end() || !InRange(hitboxIt->second, dx, dy)) {
            result.reason = "gravity cancel target is outside the current aggregate hitbox";
            return result;
        }
        if (config.playstyle == Playstyle::Passive) {
            result.reason = "Passive profile refuses offensive gravity cancel";
            return result;
        }
        result.action = CombatAction::GravityCancel;
        result.eligible = true;
        result.gravityCancelEligible = true;
        result.inputReady = false;
        result.reason = "gravity-cancel candidate validated; input remains fail-closed";
        return result;
    }

    if (!you.airborneKnown) {
        result.reason = "airborne state is not confirmed";
        return result;
    }
    if (config.autoDodge && !you.dodgeAvailableKnown) {
        result.reason = "dodge availability is not confirmed";
        return result;
    }

    if (config.autoDodge && snapshot.enemy.attackingKnown && snapshot.enemy.attacking &&
        you.dodgeAvailable > 0 && distance <= config.spacing + 140.0) {
        result.action = CombatAction::Dodge;
        result.eligible = true;
        result.reason = "defensive dodge candidate validated; input remains fail-closed";
        return result;
    }

    if (config.recoveryAssist && you.airborne && you.recoveryOptionsKnown &&
        you.recoveryOptions <= 1 && snapshot.stageGeometryValid) {
        result.action = CombatAction::Recover;
        result.eligible = true;
        result.reason = "recovery candidate validated by stage geometry";
        return result;
    }

    // Dash, fast-fall and jump availability are intentionally not inferred
    // from a current dashing/airborne bit. A future probe can add explicit
    // availability fields without changing this module's fail-closed contract.
    if (!config.autoDodge && !config.recoveryAssist) {
        result.reason = "mobility policies disabled";
    } else {
        result.reason = "no mobility action has complete resource/timing evidence";
    }
    return result;
}

}  // namespace xpe::internal
