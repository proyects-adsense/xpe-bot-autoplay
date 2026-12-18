#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace xpe::internal::offsets {

// ============================================================================
//  AIR runtime
// ============================================================================
inline constexpr std::uintptr_t GCHeapSlotRva = 0x01218E08;
inline constexpr std::uintptr_t StaticRootRva  = 0x01218FF0;

inline constexpr std::array<std::uintptr_t, 5> StaticChain = {
    0x078, 0x0D8, 0x3A8, 0x360, 0x038
};

// ============================================================================
//  Entity field offsets (semantic, community values)
// ============================================================================
inline constexpr std::uintptr_t EntityDisplayCache    = 0x4C8;
inline constexpr std::uintptr_t DisplayCacheY         = 0x140;
inline constexpr std::uintptr_t DisplayCacheX         = 0x148;
inline constexpr std::uintptr_t EntityFacing          = 0x118;
inline constexpr std::uintptr_t EntityAirborne        = 0x134;
inline constexpr std::uintptr_t EntityDash            = 0x1AC;
inline constexpr std::uintptr_t EntityStun            = 0x180;
inline constexpr std::uintptr_t EntityDead            = 0x264;
inline constexpr std::uintptr_t EntityEdgeState       = 0x154;
inline constexpr std::uintptr_t EntityStocks          = 0x2A4;
inline constexpr std::uintptr_t EntityRecoveryOptions = 0x220;
inline constexpr std::uintptr_t EntityKnockedBack     = 0x08C;
inline constexpr std::uintptr_t EntityLocalMarker     = 0x26C;
inline constexpr std::uintptr_t EntityDamage          = 0x5D8;
inline constexpr std::uintptr_t EntityLegend          = 0x3E8;
inline constexpr std::uintptr_t HeroLegendId          = 0x48;
inline constexpr std::uintptr_t EntityAttacking       = 0x0A0;
inline constexpr std::uintptr_t EntityCurrentWeapon   = 0x2C0;
inline constexpr std::uintptr_t WeaponCurrent         = 0x44;
inline constexpr std::uintptr_t WeaponId              = 0x08;

// ============================================================================
//  Manager / List layout
// ============================================================================
inline constexpr std::uintptr_t ManagerEntityVector = 0x598;
inline constexpr std::uintptr_t ManagerLocalEntity  = 0x620;
inline constexpr std::uintptr_t HeaderCount0        = 0x008;
inline constexpr std::uintptr_t HeaderData0         = 0x010;
inline constexpr std::uintptr_t HeaderCount1        = 0x010;
inline constexpr std::uintptr_t HeaderData1         = 0x018;
inline constexpr std::uintptr_t VectorData          = 0x038;
inline constexpr std::uintptr_t VectorLength        = 0x048;
inline constexpr std::uintptr_t AtomDataOffset      = 0x010;
inline constexpr std::size_t    MaxEntities         = 128;

// ============================================================================
//  COMBAT — PowerID chain (INTEGRADO desde dumper)
//  Entity -> PowerHandler -> ActivePower -> PowerType
// ============================================================================
inline constexpr std::uintptr_t EntityPowerHandler      = 0x4C8;
inline constexpr std::uintptr_t PowerHandlerActivePower = 0xE8;
inline constexpr std::uintptr_t ActivePowerType         = 0xE8;
inline constexpr std::uintptr_t ActivePowerStartFrame   = 0x74;
inline constexpr std::uintptr_t ActivePowerEndFrame     = 0x7C;
inline constexpr std::uintptr_t ActivePowerCastIndex    = 0xB4;

// ============================================================================
//  ADVANCED SEMANTICS — Placeholders (llena desde OFFSETS.md del dumper)
//  Cada 0x000 = disabled. El código usa `if constexpr` para no romper.
// ============================================================================

// --- EntityLayout (timers y contadores exactos) ---
inline constexpr std::uintptr_t EntityAttackFrame    = 0x000;  // frame actual del ataque
inline constexpr std::uintptr_t EntityHitstun        = 0x000;  // hitstun restante (timer)
inline constexpr std::uintptr_t EntityDodgeAvailable = 0x000;  // dodge disponible (>0)
inline constexpr std::uintptr_t EntityJumpsRemaining = 0x000;  // saltos aéreos restantes
inline constexpr std::uintptr_t EntityDodgeLockTimer = 0x000;  // cooldown de dodge

// --- InputController (PREDICCIÓN AVANZADA) ---
// 12 campos: active device, committed/cooked masks, keyboard down/action masks
inline constexpr std::uintptr_t InputControllerPointer    = 0x000;  // Entity -> InputController
inline constexpr std::uintptr_t InputControllerMaskDown   = 0x000;  // keyboard down mask
inline constexpr std::uintptr_t InputControllerMaskAction = 0x000;  // action-this-frame mask

// --- HitParameters (Kill confirms exactos) ---
// 19 campos: base damage, variable/fixed/fire/cast impulse, fixed stun
inline constexpr std::uintptr_t HitParamBaseDamage = 0x000;
inline constexpr std::uintptr_t HitParamFixedStun  = 0x000;

// --- Stage Geometry / Camera (Offstage + ESP) ---
inline constexpr std::uintptr_t StageBoundsMinX     = 0x000;
inline constexpr std::uintptr_t StageBoundsMaxX     = 0x000;
inline constexpr std::uintptr_t StageLedgeLeftY     = 0x000;
inline constexpr std::uintptr_t StageLedgeRightY    = 0x000;
inline constexpr std::uintptr_t CameraMatrixPointer = 0x000;

}  // namespace xpe::internal::offsets
