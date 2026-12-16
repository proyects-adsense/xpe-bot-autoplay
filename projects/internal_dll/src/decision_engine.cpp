#include "xpe_internal/decision_engine.h"

#include <cmath>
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

    if (!botEnabled) {
        state.kind = DecisionKind::Disabled;
        state.label = "automation disabled - press F1 or use Dashboard";
        return state;
    }
    if (!snapshot.processSafe || !snapshot.gameFocused) {
        state.kind = DecisionKind::SafeHold;
        state.label = "SAFE HOLD - game not focused or process unsafe";
        return state;
    }
    if (snapshot.entityList.status != "entity-list-valid" ||
        !snapshot.runtimeConfirmed) {
        state.kind = DecisionKind::WaitingForRuntime;
        state.label = "waiting for conclusive internal Entity runtime";
        return state;
    }
    if (!snapshot.haveYou) {
        state.kind = DecisionKind::WaitingForLocalPlayer;
        state.label = "waiting for conclusive local player identification";
        return state;
    }
    if (!snapshot.haveEnemy) {
        state.kind = DecisionKind::WaitingForOpponent;
        state.label = "waiting for conclusive opponent identification";
        return state;
    }
    if (!snapshot.you.weaponKnown) {
        state.kind = DecisionKind::WaitingForWeapon;
        state.label = "waiting for confirmed current weapon";
        return state;
    }

    // PowerID and hitbox timing are not promoted from an unconfirmed Entity
    // byte. Keep the bot observe-only until a separate runtime sample proves
    // the attack source and a reviewed input policy is enabled.
    state.kind = DecisionKind::ObserveOnly;
    state.label = std::string("observe-only / ") + PlaystyleName(config.playstyle) +
                  " / " + DecisionContextName(state.context);
    state.maySendInput = false;
    return state;
}

}  // namespace xpe::internal
