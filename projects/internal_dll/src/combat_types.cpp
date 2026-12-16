#include "xpe_internal/combat_types.h"

namespace xpe::internal {

const char* CombatActionName(CombatAction action) noexcept {
    switch (action) {
        case CombatAction::Hold: return "hold";
        case CombatAction::ComboFollowup: return "combo-followup";
        case CombatAction::GravityCancel: return "gravity-cancel";
        case CombatAction::Dodge: return "dodge";
        case CombatAction::Dash: return "dash";
        case CombatAction::FastFall: return "fast-fall";
        case CombatAction::Jump: return "jump";
        case CombatAction::Recover: return "recover";
        case CombatAction::Punish: return "punish";
        case CombatAction::EdgeGuard: return "edge-guard";
    }
    return "hold";
}

}  // namespace xpe::internal
