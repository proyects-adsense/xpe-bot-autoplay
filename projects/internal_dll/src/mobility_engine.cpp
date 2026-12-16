#include "xpe_internal/mobility_engine.h"

#include "attack_table.h"
#include "hitbox_table.h"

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

bool InRange(const AttackBox& box, double dx, double dy) {
    const float lowX = std::min(box.x1, box.x2);
    const float highX = std::max(box.x1, box.x2);
    const float lowY = std::min(box.y1, box.y2);
    const float highY = std::max(box.y1, box.y2);
    return ((dx >= lowX && dx <= highX) ||
            (-dx >= lowX && -dx <= highX)) &&
           dy >= lowY && dy <= highY;
}

double ActorDistance(const Actor& a, const Actor& b) {
    const double dx = a.position.x - b.position.x;
    const double dy = a.position.y - b.position.y;
    return std::sqrt(dx * dx + dy * dy);
}

}  // namespace

MobilityReport MobilityEngine::Evaluate(const RuntimeSnapshot& snapshot,
                                        const UiConfig& config) const {
    MobilityReport result;

    // ---- Gate 0: automation ----
    if (!config.autoPlayEnabled) {
        result.reason = "automation disabled";
        return result;
    }

    // ---- Gate 1: need local actor (enemy not always required) ----
    if (!ValidLocal(snapshot)) {
        result.reason = "mobility waiting for validated local actor";
        return result;
    }

    const Actor& you = snapshot.you;
    const bool hasEnemy = HasValidEnemy(snapshot);
    const Actor* enemy = hasEnemy ? &snapshot.enemy : nullptr;
    const bool youAirborne = you.airborneKnown && you.airborne > 0;

    // ========================================================================
    //  PRIORITY 1: RECOVERY (survival — highest priority)
    // ========================================================================
    if (config.recoveryAssist && youAirborne &&
        you.recoveryOptionsKnown && you.jumpsRemainingKnown) {
        if (you.recoveryOptions <= 1 || you.jumpsRemaining <= 0) {
            if (snapshot.stageGeometryValid) {
                float score = 0.85f;
                if (you.recoveryOptions <= 0 && you.jumpsRemaining <= 0) {
                    score = 0.98f;
                    result.reason = "emergency recovery (no resources left)";
                } else if (you.recoveryOptions <= 1) {
                    score = 0.92f;
                    result.reason = "recovery candidate (low recovery options)";
                } else {
                    result.reason = "recovery candidate (out of jumps)";
                }
                result.action = CombatAction::Recover;
                result.eligible = true;
                result.score = score;
                return result;
            }
        }
    }

    // ========================================================================
    //  PRIORITY 2: GRAVITY CANCEL (offensive mobility — high value)
    // ========================================================================
    if (config.autoDodge && youAirborne && hasEnemy) {
        // Passive profile refuses offensive GC
        if (config.playstyle == Playstyle::Passive) {
            result.reason = "Passive profile refuses offensive gravity cancel";
            return result;
        }

        // Need complete evidence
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
            result.reason = "gravity cancel frame is outside validated startup window";
            return result;
        }

        // Enemy must be in hitbox range for GC to be useful
        const double dx = enemy->position.x - you.position.x;
        const double dy = enemy->position.y - you.position.y;

        const auto& hitboxes = get_hitbox_table();
        const auto hitboxIt = hitboxes.find(you.attackId);
        if (hitboxIt == hitboxes.end() || !InRange(hitboxIt->second, dx, dy)) {
            result.reason = "gravity cancel target is outside current aggregate hitbox";
            return result;
        }

        // Score: frame-perfect GC gets highest value
        const int framesToHit = static_cast<int>(attack.startup_frames) - you.attackFrame;
        float score = 0.72f;
        if (framesToHit <= 2)      score = 0.95f;  // frame perfect
        else if (framesToHit <= 5) score = 0.85f;
        else if (framesToHit <= 8) score = 0.78f;

        // Bonus if enemy at kill percent (high-value target)
        if (enemy->damageKnown && enemy->damage > 100.0) {
            score = (std::min)(score + 0.05f, 1.0f);
        }

        result.action = CombatAction::GravityCancel;
        result.eligible = true;
        result.gravityCancelEligible = true;
        result.score = score;
        result.reason = "gravity-cancel candidate validated";
        return result;
    }

    // ========================================================================
    //  PRIORITY 3: DEFENSIVE DODGE (frame-timed)
    // ========================================================================
    if (config.autoDodge) {
        if (!you.airborneKnown) {
            result.reason = "airborne state is not confirmed";
            return result;
        }
        if (!you.dodgeAvailableKnown) {
            result.reason = "dodge availability is not confirmed";
            return result;
        }
        if (you.dodgeAvailable <= 0) {
            result.reason = "no dodge available";
            return result;
        }

        if (hasEnemy && enemy->attackingKnown && enemy->attacking) {
            const double distance = ActorDistance(*enemy, you);
            const double maxRange = static_cast<double>(config.spacing) + 140.0;

            if (distance <= maxRange) {
                bool shouldDodge = true;
                float score = 0.75f;

                // Frame-based timing if enemy attack data available
                if (enemy->attackIdKnown && enemy->attackFrameKnown) {
                    const auto& attacks = get_attack_table();
                    const auto atkIt = attacks.find(enemy->attackId);
                    if (atkIt != attacks.end()) {
                        const AttackData& enemyAtk = atkIt->second;
                        const int framesToEnemyHit =
                            static_cast<int>(enemyAtk.startup_frames) - enemy->attackFrame;

                        if (framesToEnemyHit > 10) {
                            // Attack won't land soon — don't waste dodge
                            shouldDodge = false;
                            result.reason = "enemy attack not imminent";
                        } else if (framesToEnemyHit <= 3) {
                            score = 0.95f;  // hit imminent — critical
                        } else if (framesToEnemyHit <= 6) {
                            score = 0.88f;  // good timing
                        } else {
                            score = 0.78f;  // acceptable timing
                        }
                    }
                }

                if (shouldDodge) {
                    result.action = youAirborne
                        ? CombatAction::DodgeAir
                        : CombatAction::DodgeGround;
                    result.eligible = true;
                    result.dodgeAvailable = true;
                    result.score = score;
                    result.reason = "defensive dodge (incoming attack)";
                    return result;
                }
            }
        }
    }

    // ========================================================================
    //  PRIORITY 4: JUMP FOR AERIAL PRESSURE
    // ========================================================================
    if (!youAirborne && hasEnemy &&
        you.jumpsRemainingKnown && you.jumpsRemaining > 0 &&
        config.playstyle != Playstyle::Passive) {
        const double dx = enemy->position.x - you.position.x;
        const double dy = enemy->position.y - you.position.y;
        const double distance = std::sqrt(dx * dx + dy * dy);

        // Enemy above us → jump to pressure
        if (dy > 80.0 && distance < 300.0) {
            result.action = CombatAction::Jump;
            result.eligible = true;
            result.jumpAvailable = true;
            result.score = 0.65f;
            result.reason = "jump to pressure airborne enemy";
            return result;
        }
    }

    // ========================================================================
    //  PRIORITY 5: DASH TO CLOSE MID-RANGE
    // ========================================================================
    if (!youAirborne && hasEnemy &&
        config.playstyle != Playstyle::Passive) {
        const double distance = ActorDistance(*enemy, you);

        if (distance > 300.0 && distance < 500.0) {
            result.action = CombatAction::Dash;
            result.eligible = true;
            result.score = 0.60f;
            result.reason = "dash to close mid-range gap";
            return result;
        }
    }

    // ========================================================================
    //  Nothing applicable
    // ========================================================================
    if (!config.autoDodge && !config.recoveryAssist) {
        result.reason = "mobility policies disabled";
    } else {
        result.reason = "no mobility action has complete resource/timing evidence";
    }
    return result;
}

}  // namespace xpe::internal
