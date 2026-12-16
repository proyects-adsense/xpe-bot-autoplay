#pragma once

#include "actor.h"

#include <cstddef>
#include <cstdint>
#include <string>

namespace xpe::internal {

enum class PanelPage {
    Dashboard,
    Playstyles,
    Combat,
    Visuals,
    Settings,
};

enum class Playstyle {
    Passive,
    Balanced,
    Aggressive,
    Custom,
};

enum class DecisionContext {
    Unknown,
    Neutral,
    Advantage,
    Disadvantage,
    Punish,
};

// Configuration is UI-owned and read by the runtime through a synchronized
// snapshot. Values that require a missing runtime field stay visual/diagnostic;
// they do not authorize an input path by themselves.
struct UiConfig {
    bool autoPlayEnabled = false;
    bool espEnabled = true;
    bool espPlayers = true;
    bool espBoxes = false;
    bool espOutlines = false;
    bool espHitboxes = false;
    bool espWeapons = true;
    bool espState = true;
    bool espLines = false;
    bool espRadar = false;

    bool autoCounter = false;
    bool autoDodge = false;
    bool recoveryAssist = false;
    bool edgeGuard = false;
    bool weaponPickup = false;

    bool streamerMode = false;
    Playstyle playstyle = Playstyle::Balanced;
    int spacing = 50;
    int reactionProbability = 70;
    int pickupPriority = 50;
    int antiPattern = 35;

    int menuHotkey = 0x2D;  // VK_INSERT
    int panicHotkey = 0x23; // VK_END
};

struct DecisionState {
    DecisionKind kind = DecisionKind::WaitingForRuntime;
    DecisionContext context = DecisionContext::Unknown;
    Playstyle playstyle = Playstyle::Balanced;
    std::string label = "waiting for runtime";
    std::string combatAction = "hold";
    std::string combatReason = "combat runtime not confirmed";
    int proposedMoveId = 0;
    float score = 0.0f;
    bool combatDataValid = false;
    bool combatInputReady = false;
    bool comboEligible = false;
    bool gravityCancelEligible = false;
    bool counterEligible = false;
    bool offstageEligible = false;
    std::string comboReason = "combo data not confirmed";
    std::string mobilityReason = "mobility data not confirmed";
    std::string counterReason = "counter data not confirmed";
    std::string offstageReason = "stage geometry not confirmed";
    bool maySendInput = false;
};

const char* PlaystyleName(Playstyle style) noexcept;
const char* DecisionContextName(DecisionContext context) noexcept;
UiConfig DefaultUiConfig() noexcept;

}  // namespace xpe::internal
