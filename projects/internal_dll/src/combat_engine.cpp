#include "xpe_internal/combat_engine.h"

#include <Windows.h>
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace xpe::internal {
namespace {

constexpr std::uint64_t kMatchResetMs = 500;
constexpr std::uint64_t kAttackEdgeDebounceMs = 100;
constexpr std::uint64_t kDodgeDebounceMs = 200;
constexpr std::uint64_t kRollingWindowMs = 5000;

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
            // Adaptive: interpolate between passive (0.0) and aggressive (1.0)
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
//  Memory tracking (mutable — const Evaluate still updates it)
// ============================================================================

void CombatEngine::ResetMemory() const {
    memory_ = Memory{};
}

std::uint32_t CombatEngine::OpponentAttackCount() const {
    return memory_.opponentAttacks;
}

std::uint32_t CombatEngine::OpponentDodgeCount() const {
    return memory_.opponentDodges;
}

float CombatEngine::CurrentAggression() const {
    return memory_.cachedAggression;
}

void CombatEngine::UpdateMemory(const RuntimeSnapshot& snapshot) const {
    const auto now = static_cast<std::uint64_t>(GetTickCount64());
    auto& m = memory_;

    // ---- Runtime gap tracking (new match detection) ----
    if (!snapshot.runtimeConfirmed) {
        if (m.wasRuntimeValid) m.invalidSinceMs = now;
        m.wasRuntimeValid = false;
        return;
    }
    if (!m.wasRuntimeValid) {
        // Transitioned from invalid → valid. If gap > kMatchResetMs, new match.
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

    // ---- Stock changes ----
    if (snapshot.haveYou && snapshot.you.stocksKnown &&
        snapshot.haveEnemy && snapshot.enemy.stocksKnown) {
        if (snapshot.you.stocks < m.lastOurStocks) ++m.ourDeaths;
        if (snapshot.enemy.stocks < m.lastEnemyStocks) ++m.enemyDeaths;
        m.lastOurStocks = snapshot.you.stocks;
        m.lastEnemyStocks = snapshot.enemy.stocks;
    }

    // ---- Opponent attack frequency (rising edge debounced) ----
    if (snapshot.enemy.attackingKnown && snapshot.enemy.attacking) {
        if (now - m.lastOpponentAttackMs > kAttackEdgeDebounceMs) {
            ++m.opponentAttacks;
            ++m.recentAttacksWindow;
            m.lastOpponentAttackMs = now;
        }
    }

    // ---- Opponent dodge frequency (dashing as proxy) ----
    if (snapshot.enemy.dashingKnown && snapshot.enemy.dashing > 0) {
        if (now - m.lastOpponentDodgeMs > kDodgeDebounceMs) {
            ++m.opponentDodges;
            m.lastOpponentDodgeMs = now;
        }
    }

    // ---- Opponent airborne transitions (jumps) ----
    if (snapshot.enemy.airborneKnown && snapshot.enemy.airborne > 0) {
        ++m.opponentJumps;
    }

    // ---- Distance statistics ----
    if (snapshot.haveYou && snapshot.haveEnemy) {
        const double d = Distance(snapshot.you.position, snapshot.enemy.position);
        const double count = static_cast<double>(m.framesTracked + 1);
        m.averageDistance = (m.averageDistance * m.framesTracked + d) / count;
        m.minDistance = (std::min)(m.minDistance, d);
        m.maxDistance = (std::max)(m.maxDistance, d);
    }

    // ---- Rolling window decay ----
    if (now - m.windowStartMs > kRollingWindowMs) {
        m.recentAttacksWindow = 0;
        m.windowStartMs = now;
    }

    // ---- Track enemy stun for combo detection context ----
    if (snapshot.enemy.stunKnown && snapshot.enemy.stun > 0) {
        m.lastEnemyStunMs = now;
    }

    ++m.framesTracked;
    m.lastUpdateMs = now;
}

float CombatEngine::ComputeAggression(const RuntimeSnapshot& snapshot,
                                      const UiConfig& config) const {
    const auto& m = memory_;
    float a = 0.5f;

    // 1) Stock differential — behind: aggressive, ahead: defensive
    if (snapshot.haveYou && snapshot.you.stocksKnown &&
        snapshot.haveEnemy && snapshot.enemy.stocksKnown) {
        const int diff = snapshot.enemy.stocks - snapshot.you.stocks;
        a += diff * 0.15f;
    }

    // 2) Damage pressure — enemy near kill percent: push
    if (snapshot.haveEnemy && snapshot.enemy.damageKnown) {
        if (snapshot.enemy.damage > 100.0)      a += 0.25f;
        else if (snapshot.enemy.damage > 80.0)  a += 0.18f;
        else if (snapshot.enemy.damage > 50.0)  a += 0.08f;
    }

    // 3) Own damage — we're hurt: careful
    if (snapshot.haveYou && snapshot.you.damageKnown) {
        if (snapshot.you.damage > 100.0)        a -= 0.20f;
        else if (snapshot.you.damage > 80.0)    a -= 0.12f;
        else if (snapshot.you.damage > 50.0)    a -= 0.05f;
    }

    // 4) Opponent attack rate (attacks/sec) — spam → cautious, passive → push
    if (m.framesTracked > 60) {
        const float attackRate = static_cast<float>(m.opponentAttacks) /
                                 (static_cast<float>(m.framesTracked) / 60.0f);
        if (attackRate > 2.5f)      a -= 0.20f;  // very spammy → counter
        else if (attackRate > 1.5f) a -= 0.10f;
        else if (attackRate < 0.4f) a += 0.15f;  // very passive → pressure
    }

    // 5) Spacing preference — opponent keeps distance: chase more
    if (m.framesTracked > 120) {
        if (m.averageDistance > 400.0)      a += 0.12f;
        else if (m.averageDistance < 120.0) a -= 0.05f;
    }

    // 6) Anti-pattern variance knob from config
    a += (config.antiPattern / 100.0f - 0.5f) * 0.25f;

    a = std::clamp(a, 0.0f, 1.0f);
    memory_.cachedAggression = a;
    return a;
}

// ============================================================================
//  Priority ordering (per playstyle)
// ============================================================================

CombatAction CombatEngine::PriorityPassive(const CombatReport& report,
                                           const RuntimeSnapshot& snapshot) const {
    // Survival first
    if (report.offstage.eligible && report.offstage.recoveryNeeded) {
        return CombatAction::Recover;
    }
    // Safe edge guard — don't over-commit
    if (report.offstage.eligible && report.offstage.edgeGuardOpportunity) {
        return CombatAction::EdgeGuard;
    }
    // Only punish high-confidence windows
    if (report.counter.eligible && report.counter.punishWindow &&
        report.counter.score >= 0.75f) {
        return CombatAction::Punish;
    }
    // Only true combos, high confidence
    if (report.combo.eligible && report.combo.trueCombo &&
        report.combo.score >= 0.70f) {
        return CombatAction::ComboFollowup;
    }
    // GC only if airborne and safe
    if (report.mobility.eligible && report.mobility.gravityCancel) {
        return CombatAction::GravityCancel;
    }
    // If threatened by an attack, retreat
    if (snapshot.enemy.attackingKnown && snapshot.enemy.attacking &&
        Distance(snapshot.you.position, snapshot.enemy.position) < 200.0) {
        return CombatAction::DodgeGround;
    }
    return CombatAction::None;
}

CombatAction CombatEngine::PriorityAggressive(const CombatReport& report,
                                              const RuntimeSnapshot& snapshot) const {
    // Survival still first (never trade a stock for nothing)
    if (report.offstage.eligible && report.offstage.recoveryNeeded) {
        return CombatAction::Recover;
    }
    // Take any combo (true or soft)
    if (report.combo.eligible) {
        return CombatAction::ComboFollowup;
    }
    // Take any punish window
    if (report.counter.eligible && report.counter.punishWindow) {
        return CombatAction::Punish;
    }
    // Edge guard aggressively
    if (report.offstage.eligible && report.offstage.edgeGuardOpportunity) {
        return CombatAction::EdgeGuard;
    }
    // GC into pressure
    if (report.mobility.eligible && report.mobility.gravityCancel) {
        return CombatAction::GravityCancel;
    }
    // Always pressure if in range
    const double dist = Distance(snapshot.you.position, snapshot.enemy.position);
    if (dist < 200.0) {
        return CombatAction::AttackLight;
    }
    return CombatAction::Approach;
}

CombatAction CombatEngine::PriorityAdaptive(const CombatReport& report,
                                            const RuntimeSnapshot& snapshot,
                                            float aggression) const {
    const float t = std::clamp(aggression, 0.0f, 1.0f);
    const double dist = Distance(snapshot.you.position, snapshot.enemy.position);

    // Survival — always
    if (report.offstage.eligible && report.offstage.recoveryNeeded) {
        return CombatAction::Recover;
    }

    // Punish window — threshold scales with aggression
    if (report.counter.eligible && report.counter.punishWindow) {
        const float thresh = 0.75f - 0.30f * t;
        if (report.counter.score >= thresh) {
            return CombatAction::Punish;
        }
    }

    // Combo opportunity — true combo more permissive, soft combo needs high aggression
    if (report.combo.eligible) {
        const float thresh = report.combo.trueCombo
            ? (0.70f - 0.30f * t)
            : (0.80f - 0.30f * t);  // Soft combos need more aggression
        if (report.combo.score >= thresh) {
            return CombatAction::ComboFollowup;
        }
    }

    // Gravity cancel — neutral opportunity
    if (report.mobility.eligible && report.mobility.gravityCancel) {
        return CombatAction::GravityCancel;
    }

    // Edge guard opportunity — scale with aggression
    if (report.offstage.eligible && report.offstage.edgeGuardOpportunity &&
        t > 0.35f) {
        return CombatAction::EdgeGuard;
    }

    // Pressure based on aggression level
    if (t > 0.60f && dist < 200.0) {
        return CombatAction::AttackLight;
    }
    if (t > 0.40f && dist < 320.0) {
        return CombatAction::Approach;
    }
    // Defensive retreat if enemy is attacking close and we're passive
    if (t < 0.30f && snapshot.enemy.attackingKnown && snapshot.enemy.attacking &&
        dist < 200.0) {
        return CombatAction::DodgeGround;
    }

    return CombatAction::None;
}

// ============================================================================
//  Input gate — the single boundary. No more hardcoded false.
// ============================================================================

bool CombatEngine::CanEmitInput(const RuntimeSnapshot& snapshot,
                                const UiConfig& config,
                                const CombatReport& report) const {
    // 1) User wants the bot on
    if (!config.autoPlayEnabled) return false;

    // 2) Runtime pair confirmed
    if (!report.runtimeValid) return false;

    // 3) Schema integrity — fail-closed on drift/staleness
    if (snapshot.schema.stale) return false;
    if (snapshot.offsetsDriftDetected) return false;
    if (snapshot.staticRootLikelyStale) return false;

    // 4) Have an actual recommendation
    if (report.recommended == CombatAction::None) return false;
    if (report.recommended == CombatAction::Idle) return false;

    // 5) Actor sanity — never emit if either actor is dead/unknown
    if (!snapshot.you.valid || !snapshot.enemy.valid) return false;
    if (snapshot.you.deadKnown && snapshot.you.dead > 0) return false;
    if (snapshot.enemy.deadKnown && snapshot.enemy.dead > 0) return false;

    // 6) Score gate depends on action category
    const float aggression = (config.playstyle == Playstyle::Custom)
        ? memory_.cachedAggression : 0.5f;
    const auto profile = ProfileFor(config.playstyle, aggression);

    if (IsAttackAction(report.recommended)) {
        if (report.score < profile.attackThreshold) return false;
        // Attack actions need finite enemy position
        if (!std::isfinite(snapshot.enemy.position.x) ||
            !std::isfinite(snapshot.enemy.position.y)) return false;
    }
    // Movement + defensive actions: lower implicit threshold (score not required)

    // 7) Combo / Punish specific: require confirmed hitstun window
    if (report.recommended == CombatAction::ComboFollowup) {
        if (!report.combo.eligible || !report.combo.trueCombo) return false;
        if (!snapshot.enemy.stunKnown || snapshot.enemy.stun <= 0) return false;
    }
    if (report.recommended == CombatAction::Punish) {
        if (!report.counter.eligible || !report.counter.punishWindow) return false;
    }
    if (report.recommended == CombatAction::Recover) {
        if (!report.offstage.eligible || !report.offstage.recoveryNeeded) return false;
    }

    return true;
}

// ============================================================================
//  Main entry point
// ============================================================================

CombatReport CombatEngine::Evaluate(const RuntimeSnapshot& snapshot,
                                    const UiConfig& config) const {
    CombatReport report;
    report.runtimeValid = RuntimeReady(snapshot);
    report.decisionFrame = snapshot.sequence;

    // Memory is updated regardless of runtime validity (tracks transitions)
    UpdateMemory(snapshot);

    // Sub-engines always evaluate — they internally fail-closed
    report.combo = combo_.Evaluate(snapshot, config);
    report.counter = counter_.Evaluate(snapshot, config);
    report.mobility = mobility_.Evaluate(snapshot, config);
    report.offstage = offstage_.Evaluate(snapshot, config);

    if (!config.autoPlayEnabled) {
        report.reason = "automation disabled";
        report.inputReady = false;
        return report;
    }

    if (!report.runtimeValid) {
        report.reason = "safe hold: runtime pair not confirmed";
        report.inputReady = false;
        return report;
    }

    // Adaptive factor
    const float aggression = ComputeAggression(snapshot, config);
    report.adaptiveMode = (config.playstyle == Playstyle::Custom);
    if (report.adaptiveMode) {
        char buf[160];
        std::snprintf(buf, sizeof(buf),
                     "adaptive a=%.2f (atk=%u dodge=%u deaths %u-%u)",
                     aggression,
                     memory_.opponentAttacks,
                     memory_.opponentDodges,
                     memory_.ourDeaths,
                     memory_.enemyDeaths);
        report.adaptiveNote = buf;
    }

    // Priority resolution per playstyle
    switch (config.playstyle) {
        case Playstyle::Passive:
            report.recommended = PriorityPassive(report, snapshot);
            break;
        case Playstyle::Aggressive:
            report.recommended = PriorityAggressive(report, snapshot);
            break;
        case Playstyle::Custom:  // Adaptive
            report.recommended = PriorityAdaptive(report, snapshot, aggression);
            break;
        case Playstyle::Balanced:
        default:
            report.recommended = PriorityAdaptive(report, snapshot, 0.5f);
            break;
    }

    // Attach score + reason from the chosen source
    switch (report.recommended) {
        case CombatAction::Recover:
            report.score = report.offstage.score;
            report.reason = report.offstage.reason;
            break;
        case CombatAction::EdgeGuard:
            report.score = report.offstage.score;
            report.reason = report.offstage.reason;
            break;
        case CombatAction::Punish:
            report.score = report.counter.score;
            report.reason = report.counter.reason;
            report.proposedMoveId = report.counter.proposedMoveId;
            break;
        case CombatAction::ComboFollowup:
            report.score = report.combo.score;
            report.reason = report.combo.reason;
            report.proposedMoveId = report.combo.proposedMoveId;
            break;
        case CombatAction::GravityCancel:
            report.score = report.mobility.score;
            report.reason = report.mobility.reason;
            break;
        case CombatAction::DodgeGround:
        case CombatAction::DodgeAir:
            report.score = report.mobility.eligible ? report.mobility.score : 0.55f;
            report.reason = report.mobility.eligible ? report.mobility.reason
                                                     : "defensive dodge";
            break;
        case CombatAction::AttackLight:
        case CombatAction::AttackHeavy:
        case CombatAction::AttackSpecial:
            report.score = 0.60f;
            report.reason = "positional attack";
            break;
        case CombatAction::Approach:
            report.score = 0.50f;
            report.reason = "closing distance";
            break;
        case CombatAction::None:
        case CombatAction::Idle:
        default:
            report.reason = "no viable combat action at this frame";
            break;
    }

    // === THE CRITICAL LINE ===
    report.inputReady = CanEmitInput(snapshot, config, report);
    return report;
}

}  // namespace xpe::internal
