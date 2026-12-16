#include "xpe_internal/combat_engine.h"

#include <cmath>

namespace xpe::internal {
namespace {

bool RuntimeReady(const RuntimeSnapshot& snapshot) {
    return snapshot.processSafe && snapshot.gameFocused &&
           snapshot.runtimeConfirmed && snapshot.haveYou && snapshot.haveEnemy &&
           snapshot.you.valid && snapshot.enemy.valid &&
           std::isfinite(snapshot.you.position.x) &&
           std::isfinite(snapshot.you.position.y) &&
           std::isfinite(snapshot.enemy.position.x) &&
           std::isfinite(snapshot.enemy.position.y);
}

}  // namespace

CombatReport CombatEngine::Evaluate(const RuntimeSnapshot& snapshot,
                                    const UiConfig& config) const {
    CombatReport report;
    report.runtimeValid = RuntimeReady(snapshot);

    report.combo = combo_.Evaluate(snapshot, config);
    report.mobility = mobility_.Evaluate(snapshot, config);
    report.offstage = offstage_.Evaluate(snapshot, config);
    report.counter = counter_.Evaluate(snapshot, config);

    if (!config.autoPlayEnabled) {
        report.reason = "automation disabled";
        return report;
    }
    if (!report.runtimeValid) {
        report.reason = "combat coordinator safe hold: runtime pair not confirmed";
        return report;
    }

    // Defensive/recovery actions take precedence over a combo candidate.
    if (report.offstage.eligible &&
        report.offstage.action == CombatAction::Recover) {
        report.recommended = CombatAction::Recover;
        report.reason = report.offstage.reason;
    } else if (report.counter.punishWindow) {
        report.recommended = CombatAction::Punish;
        report.reason = report.counter.reason;
    } else if (report.combo.eligible) {
        report.recommended = CombatAction::ComboFollowup;
        report.reason = report.combo.reason;
    } else if (report.offstage.eligible) {
        report.recommended = report.offstage.action;
        report.reason = report.offstage.reason;
    } else if (report.mobility.eligible) {
        report.recommended = report.mobility.action;
        report.reason = report.mobility.reason;
    } else {
        report.reason = "no combat action has complete timing/resource evidence";
    }

    // This is the single input boundary. Even a table-validated candidate is
    // telemetry until an independently reviewed action source and explicit
    // policy arm are added. No module may flip this to true on its own.
    report.inputReady = false;
    return report;
}

}  // namespace xpe::internal
