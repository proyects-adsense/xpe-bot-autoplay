#include "xpe_internal/combo_engine.h"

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

bool Contains(const AttackBox& box, double x, double y) {
    const float lowX = std::min(box.x1, box.x2);
    const float highX = std::max(box.x1, box.x2);
    const float lowY = std::min(box.y1, box.y2);
    const float highY = std::max(box.y1, box.y2);
    return x >= lowX && x <= highX && y >= lowY && y <= highY;
}

bool InEitherFacing(const AttackBox& box, double dx, double dy) {
    return Contains(box, dx, dy) || Contains(box, -dx, dy);
}

bool HasFrame(const FrameHitboxData& data, int frame) {
    return std::any_of(data.boxes.begin(), data.boxes.end(),
                       [frame](const FrameBox& box) { return box.frame == frame; });
}

bool HasAnyFrame(const FrameHitboxData& data) {
    return !data.boxes.empty();
}

}  // namespace

ComboAssessment ComboEngine::Evaluate(const RuntimeSnapshot& snapshot,
                                       const UiConfig& config) const {
    ComboAssessment result;
    if (!config.autoPlayEnabled) {
        result.reason = "automation disabled";
        return result;
    }
    if (config.playstyle == Playstyle::Passive) {
        result.reason = "Passive profile keeps offensive combo candidates disabled";
        return result;
    }
    if (!ValidPair(snapshot)) {
        result.reason = "missing focused, validated local/opponent pair";
        return result;
    }

    const Actor& you = snapshot.you;
    const Actor& enemy = snapshot.enemy;
    if (!you.attackIdKnown || you.attackId <= 0) {
        result.reason = "current attack_id is not confirmed";
        return result;
    }
    if (!you.attackFrameKnown || you.attackFrame <= 0) {
        result.reason = "current attack frame is not confirmed";
        return result;
    }
    if (!enemy.hitstunKnown || enemy.hitstun <= 0) {
        result.reason = "opponent hitstun is not confirmed";
        return result;
    }
    if (!you.facingKnown) {
        result.reason = "local facing is not confirmed";
        return result;
    }

    const auto& attacks = get_attack_table();
    const auto currentIt = attacks.find(you.attackId);
    if (currentIt == attacks.end()) {
        result.reason = "current attack_id is absent from attack_table";
        return result;
    }
    const AttackData& current = currentIt->second;
    if (current.combo_next <= 0) {
        result.reason = "current attack has no declared combo follow-up";
        return result;
    }
    const auto nextIt = attacks.find(current.combo_next);
    if (nextIt == attacks.end()) {
        result.reason = "declared combo follow-up is absent from attack_table";
        return result;
    }

    const auto& aggregate = get_hitbox_table();
    const auto currentBoxIt = aggregate.find(you.attackId);
    const auto nextBoxIt = aggregate.find(current.combo_next);
    if (currentBoxIt == aggregate.end() || nextBoxIt == aggregate.end()) {
        result.reason = "combo attack lacks aggregate hitbox data";
        return result;
    }

    const auto& frames = get_frame_hitbox_table();
    const auto currentFramesIt = frames.find(you.attackId);
    const auto nextFramesIt = frames.find(current.combo_next);
    if (currentFramesIt == frames.end() || nextFramesIt == frames.end()) {
        result.reason = "combo attack lacks frame hitbox data";
        return result;
    }
    if (!HasFrame(currentFramesIt->second, you.attackFrame) ||
        !HasAnyFrame(nextFramesIt->second)) {
        result.reason = "live frame is outside the validated frame hitbox table";
        return result;
    }
    if (enemy.hitstun < nextIt->second.startup_frames) {
        result.reason = "remaining hitstun is shorter than follow-up startup";
        return result;
    }

    const double dx = enemy.position.x - you.position.x;
    const double dy = enemy.position.y - you.position.y;
    if (!InEitherFacing(currentBoxIt->second, dx, dy) ||
        !InEitherFacing(nextBoxIt->second, dx, dy)) {
        result.reason = "distance is outside current/follow-up aggregate hitboxes";
        return result;
    }

    result.currentAttackId = you.attackId;
    result.followupAttackId = current.combo_next;
    result.currentFrame = you.attackFrame;
    result.tableValidated = true;
    result.eligible = true;
    // The central input policy remains disabled until the PhysObject attack
    // source and a reviewed action mapping are confirmed independently.
    result.inputReady = false;
    result.reason = "true-combo candidate validated; input remains fail-closed";
    return result;
}

}  // namespace xpe::internal
