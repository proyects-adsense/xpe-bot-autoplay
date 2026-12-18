#include "xpe_internal/combat_engine.h"

#include <Windows.h>
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace xpe::internal {
namespace {

constexpr std::uint64_t kMatchResetMs       = 500;
constexpr std::uint64_t kAttackEdgeDebounceMs = 100;
constexpr std::uint64_t kDodgeDebounceMs    = 200;
constexpr std::uint64_t kJumpDebounceMs     = 300;
constexpr std::uint64_t kRollingWindowMs    = 5000;
constexpr double        kCloseRange         = 200.0;
constexpr double        kMidRange           = 320.0;
constexpr double        kLongRange          = 500.0;

bool RuntimeReady(const RuntimeSnapshot& snapshot) {
    return snapshot.processSafe && snapshot.gameFocused &&
           snapshot.runtimeConfirmed && snapshot.haveYou && snapshot.haveEnemy &&
           snapshot.you.valid && snapshot.enemy.valid &&
           std::isfinite(snapshot.you.position.x) &&
           std::isfinite(snapshot.you.position.y) &&
           std::isfinite(snapshot.enemy.position.x) &&
           std::isfinite(snapshot.enemy.position.y);
}

double Distance(const Vec2& a, const Vec2& b) noexcept {
    const double dx = a.x - b.x;
    const double dy = a.y - b.y;
    return std::sqrt(dx * dx + dy * dy);
}

struct AggressionProfile {
    float preferredSpacing;
    float comboThreshold;
    float punishThreshold;
    float attackThreshold;
};

AggressionProfile ProfileFor(Playstyle style, float aggression) {
    switch (style) {
        case Playstyle::Passive:
            return { 220.0f, 0.70f, 0.75f, 0.80f };
        case Playstyle::Aggressive:
            return { 130.0f, 0.40f, 0.45f, 0.50f };
        case Playstyle::Balanced:
            return { 175.0f, 0.55f, 0.60f, 0.65f };
        case Playstyle::Custom: {
            const float t = std::clamp(aggression, 0.0f, 1.0f);
            return {
                220.0f - 90.0f * t,
                0.70f - 0.30f * t,
                0.75f - 0.30f * t,
                0.80f - 0.30f * t,
            };
        }
    }
    return { 175.0f, 0.55f, 0.60f, 0.65f };
}

}  // namespace

// ============================================================================
//  Diagnostics accessors
// ============================================================================

void CombatEngine::ResetMemory() const { memory_ = Memory{}; }
std::uint32_t CombatEngine::OpponentAttackCount() const { return memory_.opponentAttacks; }
std::uint32_t CombatEngine::OpponentDodgeCount() const { return memory_.opponentDodges; }
std::uint32_t CombatEngine::OpponentJumpCount() const { return memory_.opponentJumps; }
std::uint32_t CombatEngine::OurDeaths() const { return memory_.ourDeaths; }
std::uint32_t CombatEngine::EnemyDeaths() const { return memory_.enemyDeaths; }
float CombatEngine::CurrentAggression() const { return memory_.cachedAggression; }
double CombatEngine::AverageDistance() const { return memory_.averageDistance; }

// ============================================================================
//  Memory tracking
// ============================================================================

void CombatEngine::UpdateMemory(const RuntimeSnapshot& snapshot) const {
    const auto now = static_cast<std::uint64_t>(GetTickCount64());
    auto& m = memory_;

    if (!snapshot.runtimeConfirmed) {
        if (m.wasRuntimeValid) m.invalidSinceMs = now;
        m.wasRuntimeValid = false;
        return;
    }
    if (!m.wasRuntimeValid) {
        if (m.invalidSinceMs > 0 && now - m.invalidSinceMs > kMatchResetMs) {
            m.framesTracked = 0;
            m.opponentAttacks = 0;
            m.opponentDodges = 0;
            m.opponentJumps = 0;
            m.ourDeaths = 0;
            m.enemyDeaths = 0;
            m.averageDistance = 0.0;
            m.minDistance = 1e9;
            m.maxDistance = 0.0;
            m.recentAttacksWindow = 0;
            m.windowStartMs = now;
        }
        m.wasRuntimeValid = true;
    }

    if (snapshot.haveYou && snapshot.you.stocksKnown &&
        snapshot.haveEnemy && snapshot.enemy.stocksKnown) {
        if (snapshot.you.stocks < m.lastOurStocks) ++m.ourDeaths;
        if (snapshot.enemy.stocks < m.lastEnemyStocks) ++m.enemyDeaths;
        m.lastOurStocks = snapshot.you.stocks;
        m.lastEnemyStocks = snapshot.enemy.stocks;
    }

    if (snapshot.enemy.attackingKnown && snapshot.enemy.attacking) {
        if (now - m.lastOpponentAttackMs > kAttackEdgeDebounceMs) {
            ++m.opponentAttacks;
            ++m.recentAttacksWindow;
            m.lastOpponentAttackMs = now;
        }
    }

    if (snapshot.enemy.dashingKnown && snapshot.enemy.dashing > 0) {
        if (now - m.lastOpponentDodgeMs > kDodgeDebounceMs) {
            ++m.opponentDodges;
            m.lastOpponentDodgeMs = now;
        }
    }

    if (snapshot.enemy.airborneKnown && snapshot.enemy.airborne > 0) {
        if (now - m.lastOpponentJumpMs > kJumpDebounceMs) {
            ++m.opponentJumps;
            m.lastOpponentJumpMs = now;
        }
    }

    if (snapshot.haveYou && snapshot.haveEnemy) {
        const double d = Distance(snapshot.you.position, snapshot.enemy.position);
        const double count = static_cast<double>(m.framesTracked + 1);
        m.averageDistance = (m.averageDistance * m.framesTracked + d) / count;
        m.minDistance = (std::min)(m.minDistance, d);
        m.maxDistance = (std::max)(m.maxDistance, d);
    }

    if (now - m.windowStartMs > kRollingWindowMs) {
        m.recentAttacksWindow = 0;
        m.windowStartMs = now;
    }

    if (snapshot.enemy.stunKnown && snapshot.enemy.stun > 0) {
        m.lastEnemyStunMs = now;
    }

    ++m.framesTracked;
    m.lastUpdateMs = now;
}

// ============================================================================
//  Adaptive aggression computation (10 factors)
// ============================================================================

float CombatEngine::ComputeAggression(const RuntimeSnapshot& snapshot,
                                      const UiConfig& config) const {
    const auto& m = memory_;
    float a = 0.5f;

    if (snapshot.haveYou && snapshot.you.stocksKnown &&
        snapshot.haveEnemy && snapshot.enemy.stocksKnown) {
        const int diff = snapshot.enemy.stocks - snapshot.you.stocks;
        a += diff * 0.15f;
    }

    if (snapshot.haveEnemy && snapshot.enemy.damageKnown) {
        if (snapshot.enemy.damage > 120.0)      a += 0.30f;
        else if (snapshot.enemy.damage > 100.0) a += 0.25f;
        else if (snapshot.enemy.damage > 80.0)  a += 0.18f;
        else if (snapshot.enemy.damage > 50.0)  a += 0.08f;
    }

    if (snapshot.haveYou && snapshot.you.damageKnown) {
        if (snapshot.you.damage > 120.0)        a -= 0.25f;
        else if (snapshot.you.damage > 100.0)   a -= 0.20f;
        else if (snapshot.you.damage > 80.0)    a -= 0.12f;
        else if (snapshot.you.damage > 50.0)    a -= 0.05f;
    }

    if (m.framesTracked > 60) {
        const float attackRate = static_cast<float>(m.opponentAttacks) /
                                 (static_cast<float>(m.framesTracked) / 60.0f);
        if (attackRate > 3.0f)      a -= 0.25f;
        else if (attackRate > 2.5f) a -= 0.20f;
        else if (attackRate > 1.5f) a -= 0.10f;
        else if (attackRate < 0.4f) a += 0.15f;
    }

    if (m.framesTracked > 120) {
        const float dodgeRate = static_cast<float>(m.opponentDodges) /
                                (static_cast<float>(m.framesTracked) / 60.0f);
        if (dodgeRate > 1.5f) a += 0.10f;
    }

    if (m.framesTracked > 120) {
        if (m.averageDistance > 400.0)      a += 0.12f;
        else if (m.averageDistance < 120.0) a -= 0.05f;
    }

    if (m.ourDeaths > m.enemyDeaths) a += 0.15f;
    if (m.enemyDeaths > m.ourDeaths) a -= 0.10f;

    if (m.recentAttacksWindow >= 8) a -= 0.15f;
    else if (m.recentAttacksWindow <= 1 && m.framesTracked > 300) a += 0.10f;

    a += (config.antiPattern / 100.0f - 0.5f) * 0.25f;
    a += (config.reactionProbability / 100.0f - 0.5f) * 0.10f;

    a = std::clamp(a, 0.0f, 1.0f);
    memory_.cachedAggression = a;
    return a;
}

// ============================================================================
//  Positional attack selection
// ============================================================================

CombatAction CombatEngine::ChoosePositionalAttack(const RuntimeSnapshot& snapshot) const {
    if (!snapshot.haveYou || !snapshot.haveEnemy) return CombatAction::Hold;
    const double dist = Distance(snapshot.you.position, snapshot.enemy.position);

    if (snapshot.enemy.airborneKnown && snapshot.enemy.airborne > 0 &&
        dist < kCloseRange) {
        return CombatAction::AttackAerial;
    }
    if (snapshot.enemy.damageKnown && snapshot.enemy.damage > 100.0 &&
        dist < kCloseRange) {
        return CombatAction::AttackHeavy;
    }
    if (dist < kCloseRange) {
        return CombatAction::AttackLight;
    }
    if (dist < kMidRange) {
        return CombatAction::AttackSpecial;
    }
    return CombatAction::Approach;
}

// ============================================================================
//  Priority resolvers (con PredictionEngine integrado)
// ============================================================================

CombatAction CombatEngine::PriorityPassive(const CombatReport& report,
                                           const RuntimeSnapshot& snapshot) const {
    // 1) Survival first
    if (report.offstage.eligible && report.offstage.recoveryNeeded) {
        return CombatAction::Recover;
    }
    // 2) Safe edge guard
    if (report.offstage.eligible && report.offstage.edgeGuardOpportunity) {
        return CombatAction::EdgeGuard;
    }
    // 3) High-confidence punish windows
    if (report.counter.eligible && report.counter.punishWindow &&
        report.counter.score >= 0.75f) {
        return CombatAction::Punish;
    }
    // 4) Only true combos, high confidence
    if (report.combo.eligible && report.combo.trueCombo &&
        report.combo.score >= 0.70f) {
        return CombatAction::ComboFollowup;
    }
    // 5) GC only if airborne and safe
    if (report.mobility.eligible && report.mobility.gravityCancelEligible) {
        return CombatAction::GravityCancel;
    }
    // 6) Threat → defensive dodge
    if (snapshot.haveYou && snapshot.haveEnemy &&
        snapshot.enemy.attackingKnown && snapshot.enemy.attacking &&
        Distance(snapshot.you.position, snapshot.enemy.position) < kCloseRange) {
        return CombatAction::DodgeGround;
    }
    // 7) Mid-attack: hold (avoid double-tap)
    if (snapshot.you.attackingKnown && snapshot.you.attacking) {
        return CombatAction::Hold;
    }
    // 8) Damage farming — enemy idle + in range → farm
    if (snapshot.haveYou && snapshot.haveEnemy) {
        const bool enemyThreat =
            snapshot.enemy.attackingKnown && snapshot.enemy.attacking;
        if (!enemyThreat) {
            const double dist =
                Distance(snapshot.you.position, snapshot.enemy.position);
            if (dist < kCloseRange) {
                return ChoosePositionalAttack(snapshot);
            }
        }
    }
    return CombatAction::Hold;
}

CombatAction CombatEngine::PriorityAggressive(const CombatReport& report,
                                              const RuntimeSnapshot& snapshot) const {
    // 1) Survival — never trade a stock
    if (report.offstage.eligible && report.offstage.recoveryNeeded) {
        return CombatAction::Recover;
    }
    // 2) Any combo (true or soft)
    if (report.combo.eligible) {
        return CombatAction::ComboFollowup;
    }
    // 3) Any punish window
    if (report.counter.eligible && report.counter.punishWindow) {
        return CombatAction::Punish;
    }
    // 4) Aggressive edge guard
    if (report.offstage.eligible && report.offstage.edgeGuardOpportunity) {
        return CombatAction::EdgeGuard;
    }
    // 5) GC into pressure
    if (report.mobility.eligible && report.mobility.gravityCancelEligible) {
        return CombatAction::GravityCancel;
    }

    // 6) PREDICTION — el enemigo va a atacar
    if (currentPrediction_.enemyWillAttack && currentPrediction_.attackIsImminent) {
        // Si el enemigo NO puede esquivar (stun o dodge lock): castigamos
        if (currentPrediction_.enemyIsStunned ||
            currentPrediction_.enemyIsInDodgeLock) {
            if (snapshot.haveYou && snapshot.haveEnemy) {
                const double dist = Distance(snapshot.you.position, snapshot.enemy.position);
                if (dist < kCloseRange) return ChoosePositionalAttack(snapshot);
            }
        }
        // Si el enemigo puede esquivar pero estamos fuera de su rango: presionar
        // Si el enemigo puede esquivar y estamos en rango: dodge defensivo
        if (snapshot.haveYou && snapshot.haveEnemy) {
            const double dist = Distance(snapshot.you.position, snapshot.enemy.position);
            if (dist < kCloseRange && currentPrediction_.enemyCanDodge) {
                return CombatAction::DodgeGround;
            }
        }
    }

    // 7) Always pressure if in range
    if (snapshot.haveYou && snapshot.haveEnemy) {
        const double dist = Distance(snapshot.you.position, snapshot.enemy.position);
        if (dist < kCloseRange) {
            return ChoosePositionalAttack(snapshot);
        }
        return CombatAction::Approach;
    }
    return CombatAction::Hold;
}

CombatAction CombatEngine::PriorityBalanced(const CombatReport& report,
                                            const RuntimeSnapshot& snapshot) const {
    // 1) Survival
    if (report.offstage.eligible && report.offstage.recoveryNeeded) {
        return CombatAction::Recover;
    }
    // 2) True combo first
    if (report.combo.eligible && report.combo.trueCombo &&
        report.combo.score >= 0.55f) {
        return CombatAction::ComboFollowup;
    }
    // 3) Punish window
    if (report.counter.eligible && report.counter.punishWindow &&
        report.counter.score >= 0.60f) {
        return CombatAction::Punish;
    }
    // 4) GC
    if (report.mobility.eligible && report.mobility.gravityCancelEligible) {
        return CombatAction::GravityCancel;
    }
    // 5) Edge guard
    if (report.offstage.eligible && report.offstage.edgeGuardOpportunity) {
        return CombatAction::EdgeGuard;
    }
    // 6) Soft combo only if very high score
    if (report.combo.eligible && !report.combo.trueCombo &&
        report.combo.score >= 0.80f) {
        return CombatAction::ComboFollowup;
    }

    // 7) PREDICTION — reacción a intención del enemigo
    if (currentPrediction_.enemyWillAttack && currentPrediction_.attackIsImminent) {
        if (!currentPrediction_.enemyCanDodge) {
            // Enemigo comprometido, castigamos
            if (snapshot.haveYou && snapshot.haveEnemy) {
                const double dist = Distance(snapshot.you.position, snapshot.enemy.position);
                if (dist < kCloseRange) return ChoosePositionalAttack(snapshot);
            }
        } else {
            // Enemigo puede esquivar → nosotros esquivamos también
            return CombatAction::DodgeGround;
        }
    }

    // 8) Position-based pressure
    if (snapshot.haveYou && snapshot.haveEnemy) {
        const double dist = Distance(snapshot.you.position, snapshot.enemy.position);
        if (snapshot.enemy.attackingKnown && snapshot.enemy.attacking &&
            dist < kCloseRange) {
            return CombatAction::DodgeGround;
        }
        if (dist < kMidRange) {
            return ChoosePositionalAttack(snapshot);
        }
        if (dist < kLongRange) {
            return CombatAction::Approach;
        }
    }
    return CombatAction::Hold;
}

CombatAction CombatEngine::PriorityAdaptive(const CombatReport& report,
                                            const RuntimeSnapshot& snapshot,
                                            float aggression) const {
    const float t = std::clamp(aggression, 0.0f, 1.0f);
    const double dist = snapshot.haveYou && snapshot.haveEnemy
        ? Distance(snapshot.you.position, snapshot.enemy.position)
        : 1e9;

    // 1) Survival
    if (report.offstage.eligible && report.offstage.recoveryNeeded) {
        return CombatAction::Recover;
    }

    // 2) Punish — threshold scales with aggression
    if (report.counter.eligible && report.counter.punishWindow) {
        const float thresh = 0.75f - 0.30f * t;
        if (report.counter.score >= thresh) {
            return CombatAction::Punish;
        }
    }

    // 3) Combo — true combo permissive, soft combo needs aggression
    if (report.combo.eligible) {
        const float thresh = report.combo.trueCombo
            ? (0.70f - 0.30f * t)
            : (0.80f - 0.30f * t);
        if (report.combo.score >= thresh) {
            return CombatAction::ComboFollowup;
        }
    }

    // 4) GC
    if (report.mobility.eligible && report.mobility.gravityCancelEligible) {
        return CombatAction::GravityCancel;
    }

    // 5) Edge guard — scales with aggression
    if (report.offstage.eligible && report.offstage.edgeGuardOpportunity &&
        t > 0.35f) {
        return CombatAction::EdgeGuard;
    }

    // 6) PREDICTION — reacción adaptativa
    if (currentPrediction_.enemyWillAttack && currentPrediction_.attackIsImminent) {
        if (currentPrediction_.enemyIsStunned ||
            currentPrediction_.enemyIsInDodgeLock) {
            // Enemigo sin escape → castigar con agresión
            if (dist < kCloseRange && t > 0.30f) {
                return ChoosePositionalAttack(snapshot);
            }
        } else if (currentPrediction_.enemyCanDodge) {
            // Enemigo puede esquivar → nosotros también (o pressure si somos muy agresivos)
            if (t < 0.70f) {
                return CombatAction::DodgeGround;
            }
        }
    }

    // 7) Pressure by aggression tier
    if (t > 0.60f && dist < kCloseRange) {
        return ChoosePositionalAttack(snapshot);
    }
    if (t > 0.40f && dist < kMidRange) {
        return CombatAction::Approach;
    }
    // 8) Defensive retreat
    if (t < 0.30f && snapshot.haveEnemy && snapshot.enemy.attackingKnown &&
        snapshot.enemy.attacking && dist < kCloseRange) {
        return CombatAction::DodgeGround;
    }

    return CombatAction::Hold;
}

// ============================================================================
//  Input gate — full fail-closed chain
// ============================================================================

bool CombatEngine::CanEmitInput(const RuntimeSnapshot& snapshot,
                                const UiConfig& config,
                                const CombatReport& report) const {
    if (!config.autoPlayEnabled) return false;
    if (!report.runtimeValid) return false;
    if (snapshot.schema.stale) return false;
    if (snapshot.offsetsDriftDetected) return false;
    if (snapshot.staticRootLikelyStale) return false;
    if (report.recommended == CombatAction::Hold) return false;
    if (report.recommended == CombatAction::Idle) return false;
    if (!snapshot.you.valid || !snapshot.enemy.valid) return false;
    if (snapshot.you.deadKnown && snapshot.you.dead > 0) return false;
    if (snapshot.enemy.deadKnown && snapshot.enemy.dead > 0) return false;

    const float aggression = (config.playstyle == Playstyle::Custom)
        ? memory_.cachedAggression : 0.5f;
    const auto profile = ProfileFor(config.playstyle, aggression);

    if (IsAttackAction(report.recommended)) {
        if (report.score < profile.attackThreshold) return false;
        if (!std::isfinite(snapshot.enemy.position.x) ||
            !std::isfinite(snapshot.enemy.position.y)) return false;
    }

    switch (report.recommended) {
        case CombatAction::ComboFollowup:
            if (!report.combo.eligible) return false;
            if (!report.combo.trueCombo) return false;
            if (!report.combo.tableValidated) return false;
            if (!snapshot.enemy.hitstunKnown || snapshot.enemy.hitstun <= 0) return false;
            return true;
        case CombatAction::Punish:
            if (!report.counter.eligible) return false;
            if (!report.counter.punishWindow) return false;
            return true;
        case CombatAction::Recover:
            if (!report.offstage.eligible) return false;
            if (!report.offstage.recoveryNeeded) return false;
            return true;
        case CombatAction::EdgeGuard:
            if (!report.offstage.eligible) return false;
            if (!report.offstage.edgeGuardOpportunity) return true;
            return report.offstage.edgeGuardOpportunity;
        case CombatAction::GravityCancel:
            return report.mobility.eligible && report.mobility.gravityCancelEligible;
        case CombatAction::Dodge:
        case CombatAction::DodgeGround:
        case CombatAction::DodgeAir:
        case CombatAction::Dash:
        case CombatAction::Jump:
        case CombatAction::FastFall:
        case CombatAction::Approach:
        case CombatAction::Retreat:
        case CombatAction::AttackLight:
        case CombatAction::AttackHeavy:
        case CombatAction::AttackSpecial:
        case CombatAction::AttackAerial:
        case CombatAction::PickupWeapon:
            return true;
        case CombatAction::Hold:
        case CombatAction::Idle:
        default:
            return false;
    }
}

// ============================================================================
//  Attach score + reason
// ============================================================================

void CombatEngine::AttachScoreAndReason(CombatReport& report,
                                        const RuntimeSnapshot& snapshot) const {
    switch (report.recommended) {
        case CombatAction::Recover:
            report.score = report.offstage.score > 0.0f
                ? report.offstage.score : 0.90f;
            report.reason = !report.offstage.reason.empty()
                ? report.offstage.reason : "recovery required";
            break;
        case CombatAction::EdgeGuard:
            report.score = report.offstage.score > 0.0f
                ? report.offstage.score : 0.70f;
            report.reason = !report.offstage.reason.empty()
                ? report.offstage.reason : "edge guard opportunity";
            break;
        case CombatAction::Punish:
            report.score = report.counter.score;
            report.reason = report.counter.reason;
            report.proposedMoveId = report.counter.proposedMoveId;
            break;
        case CombatAction::ComboFollowup:
            report.score = report.combo.score;
            report.reason = report.combo.reason;
            report.proposedMoveId = report.combo.followupAttackId;
            break;
        case CombatAction::GravityCancel:
            report.score = report.mobility.score > 0.0f
                ? report.mobility.score : 0.72f;
            report.reason = !report.mobility.reason.empty()
                ? report.mobility.reason : "gravity cancel available";
            break;
        case CombatAction::DodgeGround:
        case CombatAction::DodgeAir:
        case CombatAction::Dodge:
            report.score = report.mobility.eligible
                ? report.mobility.score : 0.55f;
            report.reason = report.mobility.eligible
                ? report.mobility.reason : "defensive dodge (threat detected)";
            break;
        case CombatAction::AttackLight:
        case CombatAction::AttackHeavy:
        case CombatAction::AttackSpecial:
        case CombatAction::AttackAerial:
            report.score = 0.60f;
            report.reason = "positional attack";
            break;
        case CombatAction::Approach:
            report.score = 0.50f;
            report.reason = "closing distance";
            break;
        case CombatAction::Retreat:
            report.score = 0.45f;
            report.reason = "retreating";
            break;
        case CombatAction::Jump:
        case CombatAction::Dash:
        case CombatAction::FastFall:
            report.score = 0.50f;
            report.reason = "movement";
            break;
        case CombatAction::PickupWeapon:
            report.score = 0.55f;
            report.reason = "weapon pickup";
            break;
        case CombatAction::Hold:
        case CombatAction::Idle:
        default:
            report.score = 0.0f;
            report.reason = "no viable combat action at this frame";
            break;
    }
    (void)snapshot;
}

// ============================================================================
//  Main entry point
// ============================================================================

CombatReport CombatEngine::Evaluate(const RuntimeSnapshot& snapshot,
                                    const UiConfig& config) const {
    CombatReport report;
    report.runtimeValid = RuntimeReady(snapshot);
    report.decisionFrame = snapshot.sequence;

    UpdateMemory(snapshot);

    // Sub-engines
    report.combo    = combo_.Evaluate(snapshot, config);
    report.counter  = counter_.Evaluate(snapshot, config);
    report.mobility = mobility_.Evaluate(snapshot, config);
    report.offstage = offstage_.Evaluate(snapshot, config);

    // PREDICTION — evalúa intención del enemigo (1-2 frames antes del ataque)
    if (snapshot.haveEnemy && snapshot.haveYou) {
        currentPrediction_ = predictor_.Predict(
            snapshot.enemy, snapshot.you,
            static_cast<float>(snapshot.timestampMs));
    } else {
        currentPrediction_ = PredictionResult{};
    }

    if (!config.autoPlayEnabled) {
        report.reason = "automation disabled";
        report.recommended = CombatAction::Hold;
        report.inputReady = false;
        return report;
    }

    if (!report.runtimeValid) {
        report.reason = "safe hold: runtime pair not confirmed";
        report.recommended = CombatAction::Hold;
        report.inputReady = false;
        return report;
    }

    // Adaptive factor
    const float aggression = ComputeAggression(snapshot, config);
    report.adaptiveMode = (config.playstyle == Playstyle::Custom);
    if (report.adaptiveMode) {
        char buf[192];
        std::snprintf(buf, sizeof(buf),
                     "adaptive a=%.2f (atk=%u dodge=%u jump=%u deaths %u-%u)",
                     aggression,
                     memory_.opponentAttacks,
                     memory_.opponentDodges,
                     memory_.opponentJumps,
                     memory_.ourDeaths,
                     memory_.enemyDeaths);
        report.adaptiveNote = buf;
    }

    // Priority resolution
    switch (config.playstyle) {
        case Playstyle::Passive:
            report.recommended = PriorityPassive(report, snapshot);
            break;
        case Playstyle::Aggressive:
            report.recommended = PriorityAggressive(report, snapshot);
            break;
        case Playstyle::Balanced:
            report.recommended = PriorityBalanced(report, snapshot);
            break;
        case Playstyle::Custom:
            report.recommended = PriorityAdaptive(report, snapshot, aggression);
            break;
    }

    AttachScoreAndReason(report, snapshot);

    report.inputReady = CanEmitInput(snapshot, config, report);
    return report;
}

}  // namespace xpe::internal
