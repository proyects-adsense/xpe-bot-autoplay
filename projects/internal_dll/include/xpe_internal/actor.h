#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace xpe::internal {

struct Vec2 {
    double x = 0.0;
    double y = 0.0;
};

// Intención cruda del enemigo leída desde InputController
struct InputIntent {
    bool hasIntent = false;
    std::uint32_t committedMask = 0;  // teclas pulsadas este frame
    std::uint32_t cookedMask = 0;     // acciones cocinadas (buffer)
    float urgency = 0.0f;             // 0..1 — qué tan cerca está de atacar
};

struct Actor {
    std::uintptr_t entity = 0;
    bool valid = false;
    Vec2 position{};
    std::uint8_t attacking = 0;
    bool attackingKnown = false;
    int attackId = 0;
    bool attackIdKnown = false;
    int attackFrame = 0;
    bool attackFrameKnown = false;
    int hitstun = 0;
    bool hitstunKnown = false;
    int weaponTypeId = 0;
    bool weaponKnown = false;
    int facing = 0;
    bool facingKnown = false;
    int airborne = 0;
    bool airborneKnown = false;
    int dashing = 0;
    bool dashingKnown = false;
    int stun = 0;
    bool stunKnown = false;
    int dead = 0;
    bool deadKnown = false;
    int edgeState = 0;
    bool edgeStateKnown = false;
    int stocks = 0;
    bool stocksKnown = false;
    int recoveryOptions = 0;
    bool recoveryOptionsKnown = false;
    int jumpsRemaining = 0;
    bool jumpsRemainingKnown = false;
    int dodgeAvailable = 0;
    bool dodgeAvailableKnown = false;
    int dodgeLockTimer = 0;
    bool dodgeLockKnown = false;
    int knockedBack = 0;
    bool knockedBackKnown = false;
    int localMarker = 0;
    bool localMarkerKnown = false;
    int legendId = 0;
    bool hasLegend = false;
    double damage = 0.0;
    bool damageKnown = false;

    // --- Predicción avanzada ---
    InputIntent input{};
};

struct EntityListSnapshot {
    std::vector<std::uintptr_t> entities;
    std::uintptr_t airBase = 0;
    std::uintptr_t staticRoot = 0;
    std::uintptr_t rootRawAtom = 0;
    std::uintptr_t chainOwner = 0;
    std::uintptr_t chainFinal = 0;
    std::uintptr_t localEntity = 0;
    std::uintptr_t header = 0;
    std::uintptr_t entries = 0;
    std::uintptr_t firstRawAtom = 0;
    std::uintptr_t firstEntity = 0;
    std::uint32_t count = 0;
    std::uint32_t scanned = 0;
    std::uint32_t validEntries = 0;
    std::uint32_t rejectedEntries = 0;
    int chainFailedAt = -1;
    std::string layout = "none";
    std::string status = "not-run";
};

struct SchemaStatus {
    bool resolved = false;
    bool verified = false;
    bool stale = false;
    int matchedCritical = 0;
    int totalCritical = 0;
    std::uint64_t lastRefreshMs = 0;
    std::uint64_t durationMs = 0;
    std::vector<std::string> missingSignatures;
    std::string message;
    std::string statusLabel = "not-run";
};

struct RuntimeSnapshot {
    EntityListSnapshot entityList{};
    std::vector<Actor> actors;
    Actor you{};
    Actor enemy{};
    bool haveYou = false;
    bool haveEnemy = false;
    bool runtimeConfirmed = false;
    bool gameFocused = false;
    bool processSafe = false;
    bool cameraValid = false;
    std::string cameraStatus = "camera-runtime-not-confirmed";
    bool stageGeometryValid = false;
    std::string stageStatus = "stage-geometry-not-confirmed";

    SchemaStatus schema{};
    bool offsetsDriftDetected = false;
    bool staticRootLikelyStale = false;
    int consecutiveReadFails = 0;
    int consecutiveChainFails = 0;

    std::uint64_t sequence = 0;
    std::uint64_t timestampMs = 0;
};

enum class DecisionKind {
    Disabled,
    WaitingForRuntime,
    WaitingForLocalPlayer,
    WaitingForOpponent,
    SafeHold,
    WaitingForWeapon,
    ObserveOnly,
    Recover,
    Dodge,
    Attack,
};

}  // namespace xpe::internal
