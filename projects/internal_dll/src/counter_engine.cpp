#include "xpe_internal/counter_engine.h"

#include "attack_table.h"
#include "frame_hitbox_table.h"
#include "hitbox_table.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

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

// Conservative: check both facings so "inside threat" is never missed.
bool Contains(const AttackBox& box, double dx, double dy) {
    const float lowX = std::min(box.x1, box.x2);
    const float highX = std::max(box.x1, box.x2);
    const float lowY = std::min(box.y1, box.y2);
    const float highY = std::max(box.y1, box.y2);
    return ((dx >= lowX && dx <= highX) ||
            (-dx >= lowX && -dx <= highX)) &&
           dy >= lowY && dy <= highY;
}

// Punish range — we must be able to reach enemy with our counter attack.
constexpr double kPunishRangeMin = 0.0;
constexpr double kPunishRangeMax = 240.0;

}  // namespace

CounterAssessment CounterEngine::Evaluate(const RuntimeSnapshot& snapshot,
                                          const UiConfig& config) const {
    CounterAssessment result;

    // ---- Gate 0: policy ----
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
    const Actor& you = snapshot.you;

    // ---- Gate 1: data integrity ----
    if (!enemy.attackingKnown || !enemy.attacking) {
        result.reason = "opponent active attack state not confirmed";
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
    // We must not be mid-attack / stunned ourselves.
    if (you.attackingKnown && you.attacking) {
        result.reason = "local actor is mid-attack";
        return result;
    }
    if (you.stunKnown && you.stun > 0) {
        result.reason = "local actor is stunned";
        return result;
    }

    // ---- Gate 2: attack table ----
    const auto& attacks = get_attack_table();
    const auto attackIt = attacks.find(enemy.attackId);
    if (attackIt == attacks.end()) {
        result.reason = "opponent attack_id absent from attack_table";
        return result;
    }
    const AttackData& attack = attackIt->second;

    // ---- Gate 3: recovery window ----
    const int recoveryEnd = attack.recovery_start + attack.recovery_frames;
    if (enemy.attackFrame <= attack.recovery_start ||
        enemy.attackFrame > recoveryEnd) {
        result.reason = "opponent not inside validated recovery window";
        return result;
    }
    const int windowRemaining = recoveryEnd - enemy.attackFrame;

    // ---- Gate 4: frame hitbox evidence ----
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
        result.reason = "opponent frame outside frame hitbox table";
        return result;
    }

    // ---- Gate 5: threat assessment (fail-closed) ----
    const auto& hitboxes = get_hitbox_table();
    const auto hitboxIt = hitboxes.find(enemy.attackId);
    if (hitboxIt == hitboxes.end()) {
        result.reason = "opponent attack lacks aggregate hitbox evidence";
        return result;
    }
    const double dx = snapshot.you.position.x - snapshot.enemy.position.x;
    const double dy = snapshot.you.position.y - snapshot.enemy.position.y;
    if (Contains(hitboxIt->second, dx, dy)) {
        result.reason = "recovery window validated but local actor still in threat range";
        return result;
    }

    // ---- Gate 6: reachability (we can hit back) ----
    const double dist = std::sqrt(dx * dx + dy * dy);
    if (dist < kPunishRangeMin || dist > kPunishRangeMax) {
        result.reason = "enemy outside punish range";
        return result;
    }

    // ---- All gates passed ----
    result.observedAttackId = enemy.attackId;
    result.observedFrame = enemy.attackFrame;
    result.punishWindow = true;
    result.eligible = true;

    // ---- Confidence score ----
    float score = 0.50f;

    // Longer remaining window = safer punish
    if (windowRemaining >= 15)      score += 0.25f;
    else if (windowRemaining >= 8)  score += 0.15f;
    else if (windowRemaining >= 4)  score += 0.08f;

    // Closer = safer (less travel time)
    if (dist < 100.0)      score += 0.15f;
    else if (dist < 150.0) score += 0.08f;

    // Weapon confirmed gives slight bump
    if (you.weaponKnown) score += 0.05f;

    result.score = std::clamp(score, 0.0f, 1.0f);
    result.windowRemaining = windowRemaining;

    char buf[192];
    std::snprintf(buf, sizeof(buf),
                 "punish window (opp=%d frame=%d window=%d dist=%.0f score=%.2f)",
                 enemy.attackId, enemy.attackFrame, windowRemaining, dist,
                 result.score);
    result.reason = buf;

    // ---- Input authorization ----
    // High-confidence punish windows authorize input.
    result.inputReady = result.score >= 0.65f;
    return result;
}

}  // namespace xpe::internal
