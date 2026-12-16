#pragma once

#include "actor.h"

#include <cstdint>
#include <string>

namespace xpe::internal {

enum class CombatAction {
    Hold,
    Idle,
    Approach,
    Retreat,
    Jump,
    Dash,
    FastFall,
    AttackLight,
    AttackHeavy,
    AttackSpecial,
    AttackAerial,
    Dodge,
    DodgeGround,
    DodgeAir,
    GravityCancel,
    Recover,
    EdgeGuard,
    Punish,
    ComboFollowup,
    PickupWeapon,
};

inline const char* CombatActionName(CombatAction action) noexcept {
    switch (action) {
        case CombatAction::Hold:          return "hold";
        case CombatAction::Idle:          return "idle";
        case CombatAction::Approach:      return "approach";
        case CombatAction::Retreat:       return "retreat";
        case CombatAction::Jump:          return "jump";
        case CombatAction::Dash:          return "dash";
        case CombatAction::FastFall:      return "fast-fall";
        case CombatAction::AttackLight:   return "light";
        case CombatAction::AttackHeavy:   return "heavy";
        case CombatAction::AttackSpecial: return "special";
        case CombatAction::AttackAerial:  return "aerial";
        case CombatAction::Dodge:         return "dodge";
        case CombatAction::DodgeGround:   return "dodge-ground";
        case CombatAction::DodgeAir:      return "dodge-air";
        case CombatAction::GravityCancel: return "gravity-cancel";
        case CombatAction::Recover:       return "recover";
        case CombatAction::EdgeGuard:     return "edge-guard";
        case CombatAction::Punish:        return "punish";
        case CombatAction::ComboFollowup: return "combo-followup";
        case CombatAction::PickupWeapon:  return "pickup-weapon";
    }
    return "hold";
}

inline bool IsAttackAction(CombatAction a) noexcept {
    return a == CombatAction::AttackLight || a == CombatAction::AttackHeavy ||
           a == CombatAction::AttackSpecial || a == CombatAction::AttackAerial ||
           a == CombatAction::ComboFollowup || a == CombatAction::Punish ||
           a == CombatAction::EdgeGuard || a == CombatAction::GravityCancel;
}

inline bool IsDefensiveAction(CombatAction a) noexcept {
    return a == CombatAction::Dodge || a == CombatAction::DodgeGround ||
           a == CombatAction::DodgeAir || a == CombatAction::Recover ||
           a == CombatAction::Retreat;
}

inline bool IsMovementAction(CombatAction a) noexcept {
    return a == CombatAction::Approach || a == CombatAction::Retreat ||
           a == CombatAction::Jump || a == CombatAction::Dash ||
           a == CombatAction::FastFall;
}

struct ComboAssessment {
    bool eligible = false;
    bool trueCombo = false;
    bool tableValidated = false;
    bool inputReady = false;
    int currentAttackId = 0;
    int followupAttackId = 0;
    int currentFrame = 0;
    int bufferFrames = 0;
    int chainDepth = 0;
    float score = 0.0f;
    std::string reason = "combo data not confirmed";
};

struct CounterAssessment {
    bool eligible = false;
    bool punishWindow = false;
    bool inputReady = false;
    int observedAttackId = 0;
    int observedFrame = 0;
    int windowRemaining = 0;
    int proposedMoveId = 0;
    float score = 0.0f;
    std::string reason = "counter data not confirmed";
};

struct MobilityReport {
    bool eligible = false;
    bool gravityCancelEligible = false;
    bool dodgeAvailable = false;
    bool jumpAvailable = false;
    CombatAction action = CombatAction::Hold;
    float score = 0.0f;
    std::string reason = "mobility data not confirmed";
};

struct OffstageReport {
    bool eligible = false;
    bool recoveryNeeded = false;
    bool edgeGuardOpportunity = false;
    CombatAction action = CombatAction::Hold;
    float score = 0.0f;
    std::string reason = "stage geometry not confirmed";
};

struct CombatReport {
    bool runtimeValid = false;
    bool inputReady = false;
    bool adaptiveMode = false;
    CombatAction recommended = CombatAction::Hold;
    int proposedMoveId = 0;
    float score = 0.0f;
    std::string reason = "combat runtime not confirmed";
    std::string adaptiveNote;
    std::uint64_t decisionFrame = 0;

    ComboAssessment combo{};
    CounterAssessment counter{};
    MobilityReport mobility{};
    OffstageReport offstage{};
};

}  // namespace xpe::internal
