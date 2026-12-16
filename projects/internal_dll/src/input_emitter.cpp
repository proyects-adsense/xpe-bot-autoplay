#include "xpe_internal/input_emitter.h"

#include "attack_table.h"
#include "hitbox_table.h"

#include <cmath>
#include <cstring>
#include <string>

namespace xpe::internal {
namespace {

// ---- Timing constants (ms) ----
// At 60 FPS one frame ≈ 16.67 ms. Brawlhalla's input buffer is ~5 frames, so
// we have headroom. Short holds keep inputs crisp and avoid accidental double
// triggers (e.g. holding light too long accidentally registering a second
// light on the same frame buffer).
constexpr UINT kLightHoldMs   = 25;   // ~1.5 frames — light attacks
constexpr UINT kHeavyHoldMs   = 40;   // ~2.5 frames — heavy attacks (charge window)
constexpr UINT kSpecialHoldMs = 40;   // ~2.5 frames — weapon special
constexpr UINT kDodgeHoldMs   = 25;   // ~1.5 frames — dodge (short, no drift)
constexpr UINT kGCHoldMs      = 20;   // ~1.2 frames — gravity cancel (frame-perfect)
constexpr UINT kJumpHoldMs    = 30;   // ~1.8 frames — jump
constexpr UINT kDirHoldMs     = 40;   // direction-only press

// ---- Direction resolution ----

// Which way the enemy is relative to us. +1 = right, -1 = left.
int DirectionTowardEnemy(const Actor& you, const Actor& enemy) noexcept {
    return (enemy.position.x >= you.position.x) ? 1 : -1;
}

// ---- Attack name parsing ----
// Attack names in attack_table.h follow a pattern:
//   <Weapon><Kind>[<Direction>][Heavy]
// e.g. "BaseSide", "BaseNeutral", "BaseAirSide", "BaseAirUpHeavy",
//      "SwordDown", "LanceAirDown", "AxeGroundPound"
// We parse the direction modifier so the emitter knows which key to hold.

enum class AttackDir {
    Neutral,     // no direction key
    Side,        // direction toward enemy
    Up,
    Down,
    AirNeutral,
    AirSide,
    AirUp,
    AirDown,
};

struct ParsedAttack {
    AttackDir dir = AttackDir::Neutral;
    bool isHeavy = false;
    bool valid = false;
};

ParsedAttack ParseAttackName(const char* name) {
    ParsedAttack result;
    if (!name) return result;
    std::string s(name);

    const bool isAir = s.find("Air") != std::string::npos;
    const bool isHeavy = s.find("Heavy") != std::string::npos ||
                         s.find("GroundPound") != std::string::npos;
    const bool isUp = s.find("UpHeavy") != std::string::npos;
    const bool isSide = s.find("Side") != std::string::npos;
    // "Down" appears in "Down", "DownHeavy", "GroundPound" doesn't have it
    const bool isDown = !isUp && s.find("Down") != std::string::npos;

    if (isUp) {
        result.dir = isAir ? AttackDir::AirUp : AttackDir::Up;
    } else if (isDown) {
        result.dir = isAir ? AttackDir::AirDown : AttackDir::Down;
    } else if (isSide) {
        result.dir = isAir ? AttackDir::AirSide : AttackDir::Side;
    } else {
        result.dir = isAir ? AttackDir::AirNeutral : AttackDir::Neutral;
    }
    result.isHeavy = isHeavy;
    result.valid = true;
    return result;
}

// Map a parsed attack direction + enemy side to the actual direction key.
// Returns 0 if no direction key should be held (neutral attacks).
WORD ResolveDirectionKey(AttackDir dir, const KeyBindings& kb, int toward) noexcept {
    switch (dir) {
        case AttackDir::Side:
        case AttackDir::AirSide:
            return toward > 0 ? kb.right : kb.left;
        case AttackDir::Up:
        case AttackDir::AirUp:
            return kb.up;
        case AttackDir::Down:
        case AttackDir::AirDown:
            return kb.down;
        case AttackDir::Neutral:
        case AttackDir::AirNeutral:
        default:
            return 0;
    }
}

// Emit an attack with optional direction. If direction == 0 → plain Tap.
// Otherwise → Chord (hold direction, tap attack).
bool EmitAttack(HWND window, InputGuard& guard, WORD direction,
                WORD button, UINT holdMs) {
    if (button == 0) return false;
    if (direction == 0) {
        return guard.Tap(window, button, holdMs);
    }
    return guard.Chord(window, direction, button, holdMs);
}

// Emit a followup attack by ID (from Punish/ComboFollowup). Looks up the
// attack name, parses direction, emits the correct key sequence. Falls back
// to neutral light attack if the ID isn't in the table.
bool EmitFollowupById(HWND window, InputGuard& guard, const KeyBindings& kb,
                       int attackId, int toward) {
    if (attackId <= 0) {
        return guard.Tap(window, kb.lightAttack, kLightHoldMs);
    }
    const auto& attacks = get_attack_table();
    const auto it = attacks.find(attackId);
    if (it == attacks.end()) {
        return guard.Tap(window, kb.lightAttack, kLightHoldMs);
    }
    const ParsedAttack parsed = ParseAttackName(it->second.name);
    if (!parsed.valid) {
        return guard.Tap(window, kb.lightAttack, kLightHoldMs);
    }
    const WORD button = parsed.isHeavy ? kb.heavyAttack : kb.lightAttack;
    const WORD dir = ResolveDirectionKey(parsed.dir, kb, toward);
    const UINT holdMs = parsed.isHeavy ? kHeavyHoldMs : kLightHoldMs;
    return EmitAttack(window, guard, dir, button, holdMs);
}

}  // namespace

bool InputEmitter::Emit(HWND gameWindow, InputGuard& guard,
                        const CombatReport& report,
                        const RuntimeSnapshot& snapshot,
                        const KeyBindings& bindings) const {
    // ---- Gate: full runtime confidence required ----
    if (!snapshot.haveYou || !snapshot.you.valid) return false;
    if (!snapshot.haveEnemy || !snapshot.enemy.valid) return false;
    if (!report.runtimeValid) return false;
    if (!report.inputReady) return false;
    if (report.recommended == CombatAction::Hold) return false;
    if (report.recommended == CombatAction::Idle) return false;

    const Actor& you = snapshot.you;
    const Actor& enemy = snapshot.enemy;
    const int toward = DirectionTowardEnemy(you, enemy);
    const int away = -toward;

    const WORD dirToward = (toward > 0) ? bindings.right : bindings.left;
    const WORD dirAway   = (away > 0)   ? bindings.right : bindings.left;

    switch (report.recommended) {
        // ====================================================================
        //  MOVEMENT
        // ====================================================================
        case CombatAction::Approach:
            // Sustained hold toward enemy. Released by ReleaseAll() on stop
            // or overwritten by next Emit when action changes.
            return guard.Hold(gameWindow, dirToward);

        case CombatAction::Retreat:
            return guard.Hold(gameWindow, dirAway);

        case CombatAction::Jump:
            return guard.Tap(gameWindow, bindings.jump, kJumpHoldMs);

        case CombatAction::FastFall:
            return guard.Tap(gameWindow, bindings.down, kDirHoldMs);

        case CombatAction::Dash:
            // Directional dodge = dash. Brawlhalla dash is dodge+direction
            // pressed within the same frame window.
            return guard.Chord(gameWindow, dirToward, bindings.dodge,
                               kDodgeHoldMs);

        // ====================================================================
        //  DODGE
        // ====================================================================
        case CombatAction::Dodge:
        case CombatAction::DodgeGround:
        case CombatAction::DodgeAir:
            // Neutral dodge (no direction). If you want directional dodge,
            // coordinator picks Dash instead.
            return guard.Tap(gameWindow, bindings.dodge, kDodgeHoldMs);

        // ====================================================================
        //  GRAVITY CANCEL (frame-perfect)
        // ====================================================================
        case CombatAction::GravityCancel:
            // GC = dodge + light attack pressed within the same frame while
            // airborne. Chord emits: dodge down → light down → light up
            // → dodge up. At 20ms hold this is ~1.2 frames, tightest possible
            // without literally simultaneous (which Brawlhalla doesn't require
            // — the buffer accepts 1-2 frame gap).
            return guard.Chord(gameWindow, bindings.dodge,
                               bindings.lightAttack, kGCHoldMs);

        // ====================================================================
        //  NEUTRAL ATTACKS
        // ====================================================================
        case CombatAction::AttackLight:
            // Side light toward enemy (default for positional pressure at
            // close range; ChoosePositionalAttack picks this when dist < 200)
            return guard.Chord(gameWindow, dirToward, bindings.lightAttack,
                               kLightHoldMs);

        case CombatAction::AttackHeavy:
            // Side heavy toward enemy (kill move at high damage)
            return guard.Chord(gameWindow, dirToward, bindings.heavyAttack,
                               kHeavyHoldMs);

        case CombatAction::AttackSpecial:
            // Weapon special = heavy attack with direction. Most weapons map
            // neutral heavy = "special" in Brawlhalla (Sword NSig = heavy
            // neutral, but sword "special" is technically the neutral heavy).
            // Side special = direction + heavy. We use side (toward enemy) for
            // offensive pressure.
            return guard.Chord(gameWindow, dirToward, bindings.heavyAttack,
                               kSpecialHoldMs);

        case CombatAction::AttackAerial:
            // Aerial light = neutral light while airborne (game reads
            // airborne state, no direction needed for neutral air)
            return guard.Tap(gameWindow, bindings.lightAttack, kLightHoldMs);

        // ====================================================================
        //  RECOVERY
        // ====================================================================
        case CombatAction::Recover: {
            // Recovery priority:
            // 1. Jump toward stage if jumps remain
            // 2. Up-dodge as recovery option if no jumps but recovery options
            // Assumption: "stage" is opposite the enemy (attacker is usually
            // offstage or edge, stage is toward center of arena)
            if (you.jumpsRemainingKnown && you.jumpsRemaining > 0) {
                // Jump while holding toward stage
                return guard.Chord(gameWindow, dirAway, bindings.jump,
                                   kJumpHoldMs);
            }
            if (you.recoveryOptionsKnown && you.recoveryOptions > 0) {
                // Up-dodge = directional recovery in Brawlhalla
                return guard.Chord(gameWindow, bindings.up, bindings.dodge,
                                   kDodgeHoldMs);
            }
            return false;
        }

        // ====================================================================
        //  EDGE GUARD
        // ====================================================================
        case CombatAction::EdgeGuard:
            // Side heavy toward enemy (kill move) if enemy at kill %, else
            // side light. Coordinator picks the moment; emitter delivers a
            // side heavy which is the higher-value option at kill window.
            return guard.Chord(gameWindow, dirToward, bindings.heavyAttack,
                               kHeavyHoldMs);

        // ====================================================================
        //  PUNISH (followup attack from counter engine)
        // ====================================================================
        case CombatAction::Punish: {
            // CounterEngine sets proposedMoveId when it has an attack from
            // the attack table. If set, use that specific move. Otherwise
            // fallback to side light (safe punish).
            const int moveId = report.counter.proposedMoveId;
            return EmitFollowupById(gameWindow, guard, bindings, moveId,
                                    toward);
        }

        // ====================================================================
        //  COMBO FOLLOWUP (true combo continuation)
        // ====================================================================
        case CombatAction::ComboFollowup: {
            // ComboEngine sets followupAttackId from the attack table chain.
            // If set, use it (direction parsed from attack name). Otherwise
            // fallback to neutral light.
            const int followupId = report.combo.followupAttackId;
            return EmitFollowupById(gameWindow, guard, bindings, followupId,
                                    toward);
        }

        // ====================================================================
        //  WEAPON PICKUP
        // ====================================================================
        case CombatAction::PickupWeapon:
            // Brawlhalla weapon pickup is automatic on proximity. The
            // "throw weapon" key helps drop a held weapon or trigger pickup
            // interaction depending on context.
            return guard.Tap(gameWindow, bindings.throwWeapon, kDirHoldMs);

        // ====================================================================
        //  HOLD/IDLE — explicit no-op
        // ====================================================================
        case CombatAction::Hold:
        case CombatAction::Idle:
        default:
            return false;
    }
}

}  // namespace xpe::internal
