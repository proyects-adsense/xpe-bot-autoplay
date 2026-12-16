#include "xpe_internal/combo_engine.h"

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

// Aggregate hitbox containment (either facing) — used as fallback.
bool Contains(const AttackBox& box, double x, double y) {
    const float lowX = std::min(box.x1, box.x2);
    const float highX = std::max(box.x1, box.x2);
    const float lowY = std::min(box.y1, box.y2);
    const float highY = std::max(box.y1, box.y2);
    return x >= lowX && x <= highX && y >= lowY && y <= highY;
}

// Precise facing-aware containment. Facing 1 = right, 0 = left.
bool InFacing(const AttackBox& box, double dx, double dy, int facing) {
    const double localX = (facing != 0) ? dx : -dx;
    return Contains(box, localX, dy);
}

bool FrameExists(const FrameHitboxData& data, int frame) {
    return std::any_of(data.boxes.begin(), data.boxes.end(),
                       [frame](const FrameBox& box) { return box.frame == frame; });
}

bool HasAnyFrame(const FrameHitboxData& data) {
    return !data.boxes.empty();
}

// Brawlhalla dodge startup (invuln begins ~4 frames after input).
// A follow-up with buffer >= 4 means opponent is still locked when hitbox
// activates → cannot dodge → TRUE combo.
constexpr int kDodgeStartupFrames = 4;

// Walk combo chain from a given attackId to measure depth.
int MeasureChainDepth(int followupAttackId,
                     const std::map<int, AttackData>& attacks) {
    int depth = 1;
    int walkId = followupAttackId;
    for (int i = 0; i < 8 && walkId > 0; ++i) {
        const auto it = attacks.find(walkId);
        if (it == attacks.end() || it->second.combo_next <= 0) break;
        walkId = it->second.combo_next;
        ++depth;
    }
    return depth;
}

}  // namespace

ComboAssessment ComboEngine::Evaluate(const RuntimeSnapshot& snapshot,
                                       const UiConfig& config) const {
    ComboAssessment result;

    // ---- Gate 0: policy ----
    if (!config.autoPlayEnabled) {
        result.reason = "automation disabled";
        return result;
    }
    if (config.playstyle == Playstyle::Passive) {
        result.reason = "Passive profile: offensive combos disabled";
        return result;
    }
    if (!ValidPair(snapshot)) {
        result.reason = "waiting for validated focused pair";
        return result;
    }

    const Actor& you = snapshot.you;
    const Actor& enemy = snapshot.enemy;

    // ---- Gate 1: data integrity (fail-closed) ----
    if (!you.attackIdKnown || you.attackId <= 0) {
        result.reason = "local attack_id not confirmed (PhysObject.PowerID pending)";
        return result;
    }
    if (!you.attackFrameKnown || you.attackFrame <= 0) {
        result.reason = "local attack_frame not confirmed";
        return result;
    }
    if (!enemy.hitstunKnown || enemy.hitstun <= 0) {
        result.reason = "opponent hitstun not confirmed";
        return result;
    }
    if (!you.facingKnown) {
        result.reason = "local facing not confirmed";
        return result;
    }

    // ---- Gate 2: attack table ----
    const auto& attacks = get_attack_table();
    const auto currentIt = attacks.find(you.attackId);
    if (currentIt == attacks.end()) {
        result.reason = "current attack_id absent from attack_table";
        return result;
    }
    const AttackData& current = currentIt->second;
    if (current.combo_next <= 0) {
        result.reason = "current attack has no declared combo follow-up";
        return result;
    }
    const auto nextIt = attacks.find(current.combo_next);
    if (nextIt == attacks.end()) {
        result.reason = "declared follow-up absent from attack_table";
        return result;
    }
    const AttackData& followup = nextIt->second;

    // ---- Gate 3: hitstun fits startup ----
    const int hitstun = enemy.hitstun;
    const int startup = followup.startup_frames;
    if (hitstun < startup) {
        result.reason = "remaining hitstun shorter than follow-up startup";
        return result;
    }

    // ---- Gate 4: hitbox tables ----
    const auto& aggregate = get_hitbox_table();
    const auto currentBoxIt = aggregate.find(you.attackId);
    const auto nextBoxIt = aggregate.find(current.combo_next);
    if (currentBoxIt == aggregate.end() || nextBoxIt == aggregate.end()) {
        result.reason = "attack lacks aggregate hitbox data";
        return result;
    }
    const auto& frames = get_frame_hitbox_table();
    const auto currentFramesIt = frames.find(you.attackId);
    const auto nextFramesIt = frames.find(current.combo_next);
    if (currentFramesIt == frames.end() || nextFramesIt == frames.end()) {
        result.reason = "attack lacks frame hitbox data";
        return result;
    }
    if (!FrameExists(currentFramesIt->second, you.attackFrame)) {
        result.reason = "current frame outside frame hitbox table";
        return result;
    }
    if (!HasAnyFrame(nextFramesIt->second)) {
        result.reason = "follow-up has no frame hitbox data";
        return result;
    }

    // ---- Gate 5: spatial validation (facing-aware) ----
    const double dx = enemy.position.x - you.position.x;
    const double dy = enemy.position.y - you.position.y;

    // Current attack must have hit — enemy inside hitbox on our facing side
    if (!InFacing(currentBoxIt->second, dx, dy, you.facing)) {
        result.reason = "enemy outside current attack hitbox (whiff, not combo)";
        return result;
    }
    // Follow-up aggregate must be able to reach — enemy inside on same facing
    if (!InFacing(nextBoxIt->second, dx, dy, you.facing)) {
        result.reason = "enemy outside follow-up aggregate hitbox";
        return result;
    }

    // ---- All gates passed ----
    result.currentAttackId = you.attackId;
    result.followupAttackId = current.combo_next;
    result.currentFrame = you.attackFrame;
    result.tableValidated = true;
    result.eligible = true;

    // ---- Confidence scoring ----
    const int buffer = hitstun - startup;
    const bool trueCombo = buffer >= kDodgeStartupFrames;
    const int chainDepth = MeasureChainDepth(current.combo_next, attacks);

    float score = 0.55f;
    if (buffer >= 8)      score += 0.20f;
    else if (buffer >= 4) score += 0.12f;
    else if (buffer >= 2) score += 0.05f;

    if (chainDepth >= 3)      score += 0.10f;
    else if (chainDepth == 2) score += 0.05f;

    // Aggression adjustment (cosmetic — cannot flip true/soft)
    const float agg = (config.playstyle == Playstyle::Aggressive) ? 1.0f : 0.5f;
    score += (agg - 0.5f) * 0.05f;

    result.score = std::clamp(score, 0.0f, 1.0f);
    result.trueCombo = trueCombo;
    result.bufferFrames = buffer;
    result.chainDepth = chainDepth;

    char buf[192];
    if (trueCombo) {
        std::snprintf(buf, sizeof(buf),
                     "TRUE combo %d->%d (buffer=%d chain=%d score=%.2f)",
                     you.attackId, current.combo_next, buffer, chainDepth,
                     result.score);
    } else {
        std::snprintf(buf, sizeof(buf),
                     "soft combo %d->%d (buffer=%d, opponent can dodge)",
                     you.attackId, current.combo_next, buffer);
    }
    result.reason = buf;

    // ---- Input authorization ----
    // TRUE combos with strong score authorize input. Soft combos never.
    result.inputReady = trueCombo && result.score >= 0.65f;
    return result;
}

}  // namespace xpe::internal
