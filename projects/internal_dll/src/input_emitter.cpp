#include "xpe_internal/input_emitter.h"

#include "attack_table.h"
#include "hitbox_table.h"

#include <cmath>
#include <cstring>
#include <string>

namespace xpe::internal {
namespace {

// ============================================================================
//  Timing constants (ms) — calibrated against ~60 FPS (16.67ms per frame)
// ============================================================================
//
// Brawlhalla's input buffer accepts a key-down press for 1-2 frames before
// registering. Too short → input dropped. Too long → accidental charge or
// double-trigger (e.g. holding light past the buffer registers a second light
// on the same frame, which in some cases whiffs a combo followup).
//
// The values below are the tightest that consistently register:

constexpr UINT kLightHoldMs   = 25;   // ~1.5 frames — light attacks. Short
                                       // enough to avoid charge, long enough
                                       // to register in one frame.
constexpr UINT kHeavyHoldMs   = 40;   // ~2.5 frames — heavy attacks. Heavy
                                       // attacks have a charge window; this
                                       // duration lands in the "instant
                                       // smash" zone without over-charging.
constexpr UINT kSpecialHoldMs = 40;   // ~2.5 frames — weapon special. Same as
                                       // heavy because special is usually
                                       // heavy-directional in Brawlhalla.
constexpr UINT kDodgeHoldMs   = 25;   // ~1.5 frames — dodge (short, no drift).
                                       // Dodge can trigger directional drift
                                       // if held; keep it crisp.
constexpr UINT kGCHoldMs      = 20;   // ~1.2 frames — gravity cancel. Frame-
                                       // perfect window. Anything longer risks
                                       // triggering a normal dodge instead of
                                       // the GC sequence.
constexpr UINT kJumpHoldMs    = 30;   // ~1.8 frames — jump. Slight buffer for
                                       // double-jump detection in some cases.
constexpr UINT kDirHoldMs     = 40;   // ~2.5 frames — direction-only press
                                       // (used when there's no attack behind
                                       // it, e.g. FastFall or weapon pickup).

// ============================================================================
//  Direction resolution
// ============================================================================

// Which way the enemy is relative to us. +1 = right, -1 = left.
// Uses >= so that exactly-equal x counts as "right" (avoids oscillation at
// the exact overlap position).
int DirectionTowardEnemy(const Actor& you, const Actor& enemy) noexcept {
    return (enemy.position.x >= you.position.x) ? 1 : -1;
}

// ============================================================================
//  Attack name parsing
// ============================================================================
//
// Attack names in attack_table.h follow this pattern:
//   <Weapon><Kind>[<Direction>][Heavy]
// Examples:
//   "BaseNeutral"        → neutral ground light
//   "BaseSide"           → side ground light
//   "BaseAirSide"        → side aerial light
//   "BaseAirUpHeavy"     → up aerial heavy
//   "SwordDown"          → down ground light
//   "LanceAirDown"       → down aerial light
//   "AxeGroundPound"     → ground pound (heavy)
//
// We parse the modifiers to know which direction key to hold and whether to
// press the light or heavy button.

enum class AttackDir {
    Neutral,     // no direction key (e.g. "BaseNeutral", "SwordNeutral")
    Side,        // toward enemy (e.g. "BaseSide", "SwordSide")
    Up,          // up (e.g. "BaseAirUpHeavy")
    Down,        // down (e.g. "SwordDown")
    AirNeutral,  // aerial neutral (e.g. "BaseAir")
    AirSide,     // aerial side (e.g. "SwordAirSide")
    AirUp,       // aerial up (e.g. "LanceAirUpHeavy")
    AirDown,     // aerial down (e.g. "AxeAirDown")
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

    // Air detection: "Air" substring anywhere → aerial variant
    const bool isAir = s.find("Air") != std::string::npos;

    // Heavy detection: "Heavy" suffix or "GroundPound" (which is always heavy)
    const bool isHeavy = s.find("Heavy") != std::string::npos ||
                         s.find("GroundPound") != std::string::npos;

    // Directional detection (order matters — UpHeavy contains "Heavy" which
    // contains "Heavy" but not "Down"; GroundPound contains "Pound" and "nd"
    // but we handle it via isHeavy above).
    const bool isUp = s.find("UpHeavy") != std::string::npos ||
                      s.find("AirUp") != std::string::npos;
    const bool isSide = s.find("Side") != std::string::npos;
    const bool isDown = !isUp && !isSide &&
                        (s.find("Down") != std::string::npos ||
                         s.find("GroundPound") != std::string::npos);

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
//
// Chosen over always-Chord because neutral attacks in Brawlhalla don't need
// any direction key held, and forcing a direction would turn a neutral light
// into a side light (wrong move).
bool EmitAttack(HWND window, InputGuard& guard, WORD direction,
                WORD button, UINT holdMs) {
    if (button == 0) return false;
    if (direction == 0) {
        return guard.Tap(window, button, holdMs);
    }
    return guard.Chord(window, direction, button, holdMs);
}

// Emit a followup attack by ID (from Punish/ComboFollowup). Looks up the
// attack name in the attack table, parses direction + heavy flag, emits the
// correct key sequence. Falls back to neutral light attack if the ID isn't
// in the table (defensive — never silently drop an input).
bool EmitFollowupById(HWND window, InputGuard& guard, const KeyBindings& kb,
                       int attackId, int toward) {
    // Unknown ID → safe fallback to neutral light (the most "neutral" input
    // that can't be punished by whiffing a heavy)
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

// ============================================================================
//  ResetDirection — release any sustained direction (Approach/Retreat)
// ============================================================================
//
// Called by Runtime when:
//   - Bot disabled (F1 off)
//   - Panic hotkey (END)
//   - Shutdown / DLL unload
//   - Transition from sustained (Approach/Retreat) to one-shot action
//
// Without this, the direction key would stay held across actions — e.g. after
// Approach → AttackLight, the release of A/D would fire during the attack,
// potentially canceling the attack or moving the player mid-swing.
void InputEmitter::ResetDirection(InputGuard& guard) noexcept {
    if (heldDirection_ != 0) {
        guard.Release(nullptr, heldDirection_);
        heldDirection_ = 0;
    }
}

// ============================================================================
//  Emit — main entry, translate CombatReport → keyboard input
// ============================================================================
//
// Gates (all must pass):
//   1. snapshot.haveYou && you.valid      — local actor readable
//   2. snapshot.haveEnemy && enemy.valid  — opponent readable
//   3. report.runtimeValid                — coordinator confirmed the pair
//   4. report.inputReady                  — sub-engine validated the action
//   5. recommended != Hold/Idle           — there's an actual action
//
// Any failure → return false without touching the keyboard.
bool InputEmitter::Emit(HWND gameWindow, InputGuard& guard,
                        const CombatReport& report,
                        const RuntimeSnapshot& snapshot,
                        const KeyBindings& bindings) {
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

    // ========================================================================
    //  Sustained direction management (Approach / Retreat)
    // ========================================================================
    //
    // Approach and Retreat use Hold() (sustained keydown, not Tap) so the
    // player keeps moving between frames. All other actions use Tap/Chord
    // (one-shot pulse).
    //
    // We track heldDirection_ so:
    //   - Repeating Approach across frames doesn't re-issue keydown
    //   - Switching Approach → AttackLight releases the sustained direction
    //     BEFORE the Chord fires (otherwise Chord's release step would drop
    //     the direction mid-attack and cause a whiff)
    //   - Switching Approach → Retreat releases old direction, holds new

    const bool wantsSustainedDir =
        (report.recommended == CombatAction::Approach ||
         report.recommended == CombatAction::Retreat);

    WORD targetDir = 0;
    if (wantsSustainedDir) {
        targetDir = (report.recommended == CombatAction::Approach)
            ? dirToward : dirAway;
    }

    // Release old direction if we're switching sustained direction OR leaving
    // sustained mode. This is the key fix vs the stateless version: without
    // it, the Chord for the next action would inherit the held direction and
    // then release it as part of its own cycle, leaving the player stuck.
    if (heldDirection_ != 0 && heldDirection_ != targetDir) {
        guard.Release(gameWindow, heldDirection_);
        heldDirection_ = 0;
    }

    // Sustained mode: hold target direction (idempotent — Hold checks if
    // already held). Return true so Runtime knows we emitted.
    if (wantsSustainedDir) {
        if (targetDir != 0 && heldDirection_ == 0) {
            if (guard.Hold(gameWindow, targetDir)) {
                heldDirection_ = targetDir;
            }
        }
        return true;
    }

    // ========================================================================
    //  One-shot actions
    // ========================================================================
    // From here on, every case emits a discrete pulse (Tap or Chord) that
    // returns to "no keys held" state immediately. Direction is NOT sustained
    // across frames for these.

    switch (report.recommended) {

        // ---- Movement ------------------------------------------------------
        case CombatAction::Jump:
            // Plain jump — no direction needed (jump is frame-1 aerial state
            // unless direction is held for a directional air jump)
            return guard.Tap(gameWindow, bindings.jump, kJumpHoldMs);

        case CombatAction::FastFall:
            // Down tap = fast fall (works only when airborne and no dodge)
            return guard.Tap(gameWindow, bindings.down, kDirHoldMs);

        case CombatAction::Dash:
            // Directional dodge = dash. Brawlhalla registers dash when dodge
            // is pressed WITH a direction held within the same frame window.
            return guard.Chord(gameWindow, dirToward, bindings.dodge,
                               kDodgeHoldMs);

        // ---- Dodge ---------------------------------------------------------
        case CombatAction::Dodge:
        case CombatAction::DodgeGround:
        case CombatAction::DodgeAir:
            // Neutral dodge (no direction). Directional dodge goes through
            // Dash above — coordinator picks Dash when it wants to close
            // distance, plain Dodge when it wants to avoid.
            return guard.Tap(gameWindow, bindings.dodge, kDodgeHoldMs);

        // ---- Gravity Cancel (frame-perfect) --------------------------------
        case CombatAction::GravityCancel:
            // GC = dodge + attack within ~20ms while airborne.
            // Chord fires: dodge down → light attack down → light up → dodge up.
            // At kGCHoldMs=20ms this is ~1.2 frames — tightest window without
            // literally simultaneous (which Brawlhalla's buffer accepts 1-2
            // frames anyway, so this is safe and reliable).
            return guard.Chord(gameWindow, bindings.dodge,
                               bindings.lightAttack, kGCHoldMs);

        // ---- Neutral attacks -----------------------------------------------
        case CombatAction::AttackLight:
            // Side light toward enemy (positional pressure at close range;
            // ChoosePositionalAttack in combat_engine picks this when dist
            // < 200 and enemy is not at kill percent)
            return guard.Chord(gameWindow, dirToward, bindings.lightAttack,
                               kLightHoldMs);

        case CombatAction::AttackHeavy:
            // Side heavy toward enemy (kill move at high damage — chosen by
            // ChoosePositionalAttack when enemy > 100%)
            return guard.Chord(gameWindow, dirToward, bindings.heavyAttack,
                               kHeavyHoldMs);

        case CombatAction::AttackSpecial:
            // Weapon special = side heavy in most weapons' command mapping
            // (Sword "special" is side heavy; Lance "special" is side heavy;
            // etc.). Using heavy key with direction is the correct mapping.
            return guard.Chord(gameWindow, dirToward, bindings.heavyAttack,
                               kSpecialHoldMs);

        case CombatAction::AttackAerial:
            // Neutral aerial — game reads airborne state, no direction needed.
            // If it were a directional aerial, ChoosePositionalAttack would
            // route it through EmitFollowupById with the specific attackId.
            return guard.Tap(gameWindow, bindings.lightAttack, kLightHoldMs);

        // ---- Recovery ------------------------------------------------------
        case CombatAction::Recover: {
            // Recovery priority:
            //   1. Jump toward stage (cheapest, keeps options open)
            //   2. Up-dodge as recovery if no jumps remain
            //
            // Assumption: "toward stage" = opposite enemy direction (enemy is
            // usually the one who knocked us offstage, so stage is away from
            // them). This is a heuristic — a future version can use stage
            // geometry from offsets for exact detection.
            if (you.jumpsRemainingKnown && you.jumpsRemaining > 0) {
                // Directional jump toward stage — chord keeps direction held
                // for the full jump input window.
                return guard.Chord(gameWindow, dirAway, bindings.jump,
                                   kJumpHoldMs);
            }
            if (you.recoveryOptionsKnown && you.recoveryOptions > 0) {
                // Up-dodge is a valid recovery option in Brawlhalla
                // (dodge up while airborne gives a small vertical boost)
                return guard.Chord(gameWindow, bindings.up, bindings.dodge,
                                   kDodgeHoldMs);
            }
            // No recovery resources → don't emit garbage
            return false;
        }

        // ---- Edge Guard ----------------------------------------------------
        case CombatAction::EdgeGuard:
            // Side heavy toward enemy — high-value kill option. Coordinator
            // (OffstageEngine) only fires this when enemy is offstage AND
            // low recovery, so a kill attempt is appropriate.
            return guard.Chord(gameWindow, dirToward, bindings.heavyAttack,
                               kHeavyHoldMs);

        // ---- Punish (followup attack from counter engine) ------------------
        case CombatAction::Punish: {
            // CounterEngine sets proposedMoveId when it has identified an
            // optimal counter from the attack table. If it's 0 (no specific
            // attack picked), fall back to a safe side light.
            const int moveId = report.counter.proposedMoveId;
            return EmitFollowupById(gameWindow, guard, bindings, moveId,
                                    toward);
        }

        // ---- Combo Followup (true combo continuation) ----------------------
        case CombatAction::ComboFollowup: {
            // ComboEngine sets followupAttackId from the attack table chain
            // (e.g. SwordNeutral → SwordNeutralCombo → SwordNeutralHit).
            // EmitFollowupById parses the attack name to route the direction
            // and heavy/light correctly.
            const int followupId = report.combo.followupAttackId;
            return EmitFollowupById(gameWindow, guard, bindings, followupId,
                                    toward);
        }

        // ---- Weapon Pickup -------------------------------------------------
        case CombatAction::PickupWeapon:
            // Brawlhalla's weapon pickup is proximity-based (automatic when
            // you walk over a weapon). The throw-weapon key isn't for pickup,
            // but it's the only weapon-interaction key we can use for
            // diagnostic purposes. In practice the coordinator rarely fires
            // this because proximity handles it.
            return guard.Tap(gameWindow, bindings.throwWeapon, kDirHoldMs);

        // ---- Explicit no-ops -----------------------------------------------
        case CombatAction::Approach:
        case CombatAction::Retreat:
        case CombatAction::Hold:
        case CombatAction::Idle:
        default:
            // Approach/Retreat handled above in sustained section.
            // Hold/Idle are coordinator "no action" markers.
            return false;
    }
}

}  // namespace xpe::internal
