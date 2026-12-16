#pragma once

#include "actor.h"
#include "ui_model.h"

#include <string>

namespace xpe::internal {

enum class CombatAction {
    Hold,
    ComboFollowup,
    GravityCancel,
    Dodge,
    Dash,
    FastFall,
    Jump,
    Recover,
    Punish,
    EdgeGuard,
};

struct ComboAssessment {
    bool eligible = false;
    bool tableValidated = false;
    bool inputReady = false;
    int currentAttackId = 0;
    int followupAttackId = 0;
    int currentFrame = 0;
    std::string reason = "combo data not confirmed";
};

struct MobilityAssessment {
    CombatAction action = CombatAction::Hold;
    bool eligible = false;
    bool gravityCancelEligible = false;
    bool inputReady = false;
    std::string reason = "mobility data not confirmed";
};

struct OffstageAssessment {
    CombatAction action = CombatAction::Hold;
    bool eligible = false;
    bool inputReady = false;
    std::string reason = "stage geometry not confirmed";
};

struct CounterAssessment {
    bool punishWindow = false;
    bool eligible = false;
    bool inputReady = false;
    int observedAttackId = 0;
    int observedFrame = 0;
    std::string reason = "counter data not confirmed";
};

struct CombatReport {
    bool runtimeValid = false;
    bool inputReady = false;
    CombatAction recommended = CombatAction::Hold;
    std::string reason = "combat runtime not confirmed";
    ComboAssessment combo{};
    MobilityAssessment mobility{};
    OffstageAssessment offstage{};
    CounterAssessment counter{};
};

const char* CombatActionName(CombatAction action) noexcept;

}  // namespace xpe::internal
