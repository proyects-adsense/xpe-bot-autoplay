#include "xpe_internal/counter_engine.h"

#include "attack_table.h"
#include "frame_hitbox_table.h"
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

bool Contains(const AttackBox& box, double dx, double dy) {
    const float lowX = std::min(box.x1, box.x2);
    const float highX = std::max(box.x1, box.x2);
    const float lowY = std::min(box.y1, box.y2);
    const float highY = std::max(box.y1, box.y2);
    return ((dx >= lowX && dx <= highX) ||
            (-dx >= lowX && -dx <= highX)) &&
           dy >= lowY && dy <= highY;
}

}  // namespace

CounterAssessment CounterEngine::Evaluate(const RuntimeSnapshot& snapshot,
                                          const UiConfig& config) const {
    CounterAssessment result;
    if (!config.autoPlayEnabled || !config.autoCounter) {
        result.reason = "counter policy disabled";
        return result;
    }
    if (config.playstyle == Playstyle::Passive) {
        result.reason = "Passive profile keeps punish candidates disabled";
        return result;
    }
    if (!ValidPair(snapshot)) {
        result.reason = "counter waiting for validated focused pair";
        return result;
    }

    const Actor& enemy = snapshot.enemy;
    if (!enemy.attackingKnown || !enemy.attacking) {
        result.reason = "opponent active attack state is not confirmed";
        return result;
    }
    if (!enemy.attackIdKnown || enemy.attackId <= 0 || !enemy.attackFrameKnown) {
        result.reason = "counter requires confirmed opponent attack_id and frame";
        return result;
    }
    if (!snapshot.you.weaponKnown) {
        result.reason = "counter requires confirmed local weapon";
        return result;
    }

    const auto& attacks = get_attack_table();
    const auto attackIt = attacks.find(enemy.attackId);
    if (attackIt == attacks.end()) {
        result.reason = "opponent attack_id is absent from attack_table";
        return result;
    }
    const AttackData& attack = attackIt->second;
    if (enemy.attackFrame <= attack.recovery_start ||
        enemy.attackFrame > attack.recovery_start + attack.recovery_frames) {
        result.reason = "opponent is not inside a validated recovery window";
        return result;
    }

    const auto& frameTable = get_frame_hitbox_table();
    const auto frameIt = frameTable.find(enemy.attackId);
    if (frameIt == frameTable.end()) {
        result.reason = "opponent attack lacks frame hitbox evidence";
        return result;
    }
    const bool frameKnown = std::any_of(
        frameIt->second.boxes.begin(), frameIt->second.boxes.end(),
        [&enemy](const FrameBox& box) { return box.frame == enemy.attackFrame; });
    if (!frameKnown) {
        result.reason = "opponent frame is outside the frame hitbox table";
        return result;
    }

    const auto& hitboxes = get_hitbox_table();
    const auto hitboxIt = hitboxes.find(enemy.attackId);
    if (hitboxIt == hitboxes.end()) {
        result.reason = "opponent attack lacks aggregate hitbox evidence";
        return result;
    }
    const double dx = snapshot.you.position.x - snapshot.enemy.position.x;
    const double dy = snapshot.you.position.y - snapshot.enemy.position.y;
    if (Contains(hitboxIt->second, dx, dy)) {
        result.reason = "recovery window validated but local actor is inside threat range";
        return result;
    }

    result.observedAttackId = enemy.attackId;
    result.observedFrame = enemy.attackFrame;
    result.punishWindow = true;
    result.eligible = true;
    result.inputReady = false;
    result.reason = "counter/punish candidate validated; input remains fail-closed";
    return result;
}

}  // namespace xpe::internal
