#include "xpe_internal/decision_engine.h"

#include <cmath>
#include <cstdio>
#include <string>

namespace xpe::internal {
namespace {

DecisionContext ReadContext(const RuntimeSnapshot& snapshot,
                            const UiConfig& config) {
    if (!snapshot.haveYou || !snapshot.haveEnemy) return DecisionContext::Unknown;

    const double dx = snapshot.enemy.position.x - snapshot.you.position.x;
    const double dy = snapshot.enemy.position.y - snapshot.you.position.y;
    const double distance = std::sqrt(dx * dx + dy * dy);
    if (!std::isfinite(distance)) return DecisionContext::Unknown;

    if (snapshot.enemy.attackingKnown && snapshot.enemy.attacking &&
        distance <= static_cast<double>(config.spacing) + 100.0) {
        return DecisionContext::Punish;
    }
    if (snapshot.you.damageKnown && snapshot.enemy.damageKnown) {
        if (snapshot.enemy.damage > snapshot.you.damage + 20.0) {
            return DecisionContext::Advantage;
        }
        if (snapshot.you.damage > snapshot.enemy.damage + 20.0) {
            return DecisionContext::Disadvantage;
        }
    }
    return DecisionContext::Neutral;
}

// Display name: Custom → "Adaptive" (enum unchanged, UI-label only)
const char* PlaystyleLabel(Playstyle style) noexcept {
    if (style == Playstyle::Custom) return "Adaptive";
    return PlaystyleName(style);
}

}  // namespace

DecisionState DecisionEngine::Evaluate(const RuntimeSnapshot& snapshot,
                                       bool botEnabled,
                                       const UiConfig& config) const {
    DecisionState state;
    state.playstyle = config.playstyle;
    state.context = ReadContext(snapshot, config);

    const CombatReport combat = combat_.Evaluate(snapshot, config);

    state.combatAction = CombatActionName(combat.recommended);
    state.combatReason = combat.reason;
    state.proposedMoveId = combat.combo.followupAttackId;
    state.combatDataValid = combat.runtimeValid;
    state.combatInputReady = combat.inputReady;
    state.comboEligible = combat.combo.eligible;
    state.gravityCancelEligible = combat.mobility.gravityCancelEligible;
    state.counterEligible = combat.counter.eligible;
    state.offstageEligible = combat.offstage.eligible;
    state.comboReason = combat.combo.reason;
    state.mobilityReason = combat.mobility.reason;
    state.counterReason = combat.counter.reason;
    state.offstageReason = combat.offstage.reason;
    state.score = combat.score;

    // ---- Early hard gates (in priority order) ----
    if (!botEnabled || !config.autoPlayEnabled) {
        state.kind = DecisionKind::Disabled;
        state.label = "automation disabled — F1 or Dashboard";
        state.maySendInput = false;
        return state;
    }
    if (!snapshot.processSafe || !snapshot.gameFocused) {
        state.kind = DecisionKind::SafeHold;
        state.label = "SAFE HOLD — game not focused or process unsafe";
        state.maySendInput = false;
        return state;
    }
    if (snapshot.entityList.status != "entity-list-valid" ||
        !snapshot.runtimeConfirmed) {
        state.kind = DecisionKind::WaitingForRuntime;
        state.label = "waiting for conclusive internal Entity runtime";
        state.maySendInput = false;
        return state;
    }
    if (!snapshot.haveYou) {
        state.kind = DecisionKind::WaitingForLocalPlayer;
        state.label = "waiting for local player identification";
        state.maySendInput = false;
        return state;
    }
    if (!snapshot.haveEnemy) {
        state.kind = DecisionKind::WaitingForOpponent;
        state.label = "waiting for opponent identification";
        state.maySendInput = false;
        return state;
    }
    if (!snapshot.you.weaponKnown) {
        state.kind = DecisionKind::WaitingForWeapon;
        state.label = "waiting for confirmed current weapon";
        state.maySendInput = false;
        return state;
    }

    // ---- Schema integrity (fail-closed) ----
    if (snapshot.schema.stale || snapshot.offsetsDriftDetected ||
        snapshot.staticRootLikelyStale) {
        state.kind = DecisionKind::SafeHold;
        state.label = "SCHEMA STALE — press F4 to refresh offsets";
        state.maySendInput = false;
        return state;
    }

    // ---- Final input authorization ----
    // combat.inputReady aggregates all sub-engine gates + schema checks.
    if (combat.inputReady && combat.recommended != CombatAction::Hold) {
        state.maySendInput = true;
        switch (combat.recommended) {
            case CombatAction::ComboFollowup:
                state.kind = DecisionKind::Attack;
                break;
            case CombatAction::Punish:
                state.kind = DecisionKind::Attack;
                break;
            case CombatAction::EdgeGuard:
                state.kind = DecisionKind::Attack;
                break;
            case CombatAction::GravityCancel:
                state.kind = DecisionKind::Attack;
                break;
            case CombatAction::Recover:
                state.kind = DecisionKind::Recover;
                break;
            case CombatAction::Dodge:
            case CombatAction::Dash:
                state.kind = DecisionKind::Dodge;
                break;
            case CombatAction::Jump:
            case CombatAction::FastFall:
                state.kind = DecisionKind::Dodge;
                break;
            case CombatAction::Hold:
                state.kind = DecisionKind::SafeHold;
                break;
        }
        char buf[192];
        std::snprintf(buf, sizeof(buf),
                     "%s / %s / %s (score=%.2f)",
                     CombatActionName(combat.recommended),
                     PlaystyleLabel(config.playstyle),
                     DecisionContextName(state.context),
                     combat.score);
        state.label = buf;
        return state;
    }

    // No authorizable action — observe-only with honest reason
    state.kind = DecisionKind::ObserveOnly;
    char buf[192];
    std::snprintf(buf, sizeof(buf),
                 "observe-only / %s / %s / %s",
                 PlaystyleLabel(config.playstyle),
                 DecisionContextName(state.context),
                 combat.reason.c_str());
    state.label = buf;
    state.maySendInput = false;
    return state;
}

}  // namespace xpe::internal
