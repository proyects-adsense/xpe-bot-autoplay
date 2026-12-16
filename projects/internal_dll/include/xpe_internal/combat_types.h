#pragma once

#include "actor.h"

#include <cstdint>
#include <string>

namespace xpe::internal {

enum class CombatAction {
    None,
    Idle,
    Approach,
    Retreat,
    Jump,
    Dash,
    AttackLight,
    AttackHeavy,
    AttackSpecial,
    AttackAerial,
    DodgeGround,
    DodgeAir,
    DodgeForward,
    DodgeBackward,
    GravityCancel,
    Recover,
    EdgeGuard,
    Punish,
    ComboFollowup,
    PickupWeapon,
};

inline const char* CombatActionName(CombatAction action) noexcept {
    switch (action) {
        case CombatAction::None:         return "none";
        case CombatAction::Idle:         return "idle";
        case CombatAction::Approach:     return "approach";
        case CombatAction::Retreat:      return "retreat";
        case CombatAction::Jump:         return "jump";
        case CombatAction::Dash:         return "dash";
        case CombatAction::AttackLight:  return "light";
        case CombatAction::AttackHeavy:  return "heavy";
        case CombatAction::AttackSpecial:return "special";
        case CombatAction::AttackAerial: return "aerial";
        case CombatAction::DodgeGround:  return "dodge-ground";
        case CombatAction::DodgeAir:     return "dodge-air";
        case CombatAction::DodgeForward: return "dodge-fwd";
        case CombatAction::DodgeBackward:return "dodge-back";
        case CombatAction::GravityCancel:return "gravity-cancel";
        case CombatAction::Recover:      return "recover";
        case CombatAction::EdgeGuard:    return "edge-guard";
        case CombatAction::Punish:       return "punish";
        case CombatAction::ComboFollowup:return "combo";
        case CombatAction::PickupWeapon: return "pickup";
    }
    return "unknown";
}

inline bool IsAttackAction(CombatAction a) noexcept {
    return a == CombatAction::AttackLight || a == CombatAction::AttackHeavy ||
           a == CombatAction::AttackSpecial || a == CombatAction::AttackAerial ||
           a == CombatAction::ComboFollowup || a == CombatAction::Punish ||
           a == CombatAction::EdgeGuard || a == CombatAction::GravityCancel;
}

inline bool IsMovementAction(CombatAction a) noexcept {
    return a == CombatAction::Approach || a == CombatAction::Retreat ||
           a == CombatAction::Jump || a == CombatAction::Dash;
}

inline bool IsDefensiveAction(CombatAction a) noexcept {
    return a == CombatAction::DodgeGround || a == CombatAction::DodgeAir ||
           a == CombatAction::DodgeForward || a == CombatAction::DodgeBackward ||
           a == CombatAction::Recover;
}

struct ComboReport {
    bool eligible = false;
    bool trueCombo = false;
    CombatAction action = CombatAction::None;
    int proposedMoveId = 0;
    std::uint32_t startupFrames = 0;
    std::uint32_t hitstunFrames = 0;
    std::uint32_t windowFrames = 0;
    float score = 0.0f;
    std::string chainName;
    std::string reason = "combo data not confirmed";
};

struct CounterReport {
    bool eligible = false;
    bool punishWindow = false;
    CombatAction action = CombatAction::None;
    int proposedMoveId = 0;
    std::uint32_t windowFrames = 0;
    float score = 0.0f;
    std::string reason = "counter data not confirmed";
};

struct MobilityReport {
    bool eligible = false;
    bool gravityCancel = false;
    bool dodgeAvailable = false;
    CombatAction action = CombatAction::None;
    float score = 0.0f;
    std::string reason = "mobility data not confirmed";
};

struct OffstageReport {
    bool eligible = false;
    bool recoveryNeeded = false;
    bool edgeGuardOpportunity = false;
    CombatAction action = CombatAction::None;
    float score = 0.0f;
    std::string reason = "stage geometry not confirmed";
};

struct CombatReport {
    bool runtimeValid = false;
    bool inputReady = false;
    CombatAction recommended = CombatAction::None;
    int proposedMoveId = 0;
    float score = 0.0f;
    std::string reason = "combat runtime not confirmed";

    ComboReport combo{};
    CounterReport counter{};
    MobilityReport mobility{};
    OffstageReport offstage{};

    bool adaptiveMode = false;
    std::string adaptiveNote;
    std::uint64_t decisionFrame = 0;
};

}  // namespace xpe::internal
