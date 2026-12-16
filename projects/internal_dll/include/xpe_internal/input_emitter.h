#pragma once

#include "combat_types.h"
#include "input_guard.h"
#include "ui_model.h"

#include <Windows.h>

namespace xpe::internal {

// Keyboard bindings for Brawlhalla. Defaults match the common keyboard layout
// (WASD + JKL + Space + Shift). Users with custom bindings override these via
// ConfigStore persistence (future iteration).
struct KeyBindings {
    WORD left         = 0x41;    // A
    WORD right        = 0x44;    // D
    WORD up           = 0x57;    // W
    WORD down         = 0x53;    // S
    WORD jump         = VK_SPACE;
    WORD lightAttack  = 0x4A;    // J
    WORD heavyAttack  = 0x4B;    // K
    WORD dodge        = VK_SHIFT;
    WORD throwWeapon  = 0x4C;    // L
};

// Translates a CombatReport + RuntimeSnapshot into actual keyboard input via
// InputGuard. Stateful:
//   - Sustained direction (Approach/Retreat) is held across frames.
//   - Switching to a one-shot action releases the sustained direction first,
//     then emits the action, avoiding the "Chord steals the hold" bug.
//   - ResetDirection() / ReleaseAll() must be called on bot disable/shutdown.
class InputEmitter final {
public:
    bool Emit(HWND gameWindow, InputGuard& guard,
              const CombatReport& report,
              const RuntimeSnapshot& snapshot,
              const KeyBindings& bindings);

    void ResetDirection(InputGuard& guard) noexcept;

private:
    WORD heldDirection_ = 0;
};

}  // namespace xpe::internal
