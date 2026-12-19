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
//  EntityLayout (build 8771a971 / 27349014)
//  Fuente: entity_layout.rs → ENTITY_LAYOUT_8771A971
// ============================================================================
inline constexpr std::uintptr_t EntityTeamId             = 0x198;
inline constexpr std::uintptr_t EntityPositionXRegister  = 0x19C;
inline constexpr std::uintptr_t EntityPositionYRegister  = 0x3C;
inline constexpr std::uintptr_t EntityPositionStore      = 0x2E0;
inline constexpr std::uintptr_t EntityEntityId           = 0x258;
inline constexpr std::uintptr_t EntityStateId            = 0x254;
inline constexpr std::uintptr_t EntityDamage             = 0x5D8;
inline constexpr std::uintptr_t EntityStunnedEncoded     = 0x1F4;
inline constexpr std::uintptr_t EntityStunStartMs        = 0x1A0;
inline constexpr std::uintptr_t EntityStunDurationMs     = 0x1A4;
inline constexpr std::uintptr_t EntityGameStats          = 0x448;
inline constexpr std::uintptr_t EntityPowerHandler       = 0x4C8;
inline constexpr std::uintptr_t EntityFastFallingEncoded = 0x1E4;
inline constexpr std::uintptr_t EntityDodgeLockedEncoded = 0x150;
inline constexpr std::uintptr_t EntityPostDash           = 0x7C;
inline constexpr std::uintptr_t EntityDashing            = 0xD0;
inline constexpr std::uintptr_t EntityDashRunning        = 0xD4;
inline constexpr std::uintptr_t EntityDashJumping        = 0xD8;
inline constexpr std::uintptr_t EntityWallSlideState     = 0x148;
inline constexpr std::uintptr_t EntityDashId             = 0x294;
inline constexpr std::uintptr_t EntityFacingLeftEncoded  = 0x234;
inline constexpr std::uintptr_t EntityVelocityXRegister  = 0x15C;
inline constexpr std::uintptr_t EntityVelocityYRegister  = 0x2CC;
inline constexpr std::uintptr_t EntityAirJumpXorKey      = 0x24;
inline constexpr std::uintptr_t EntityDodgeActiveEncoded = 0x58;
inline constexpr std::uintptr_t EntityAirborneEncoded    = 0x20;
inline constexpr std::uintptr_t EntityDodgeTypeId        = 0x268;
inline constexpr std::uintptr_t EntityDodgeDirectionMask = 0x274;
inline constexpr std::uintptr_t EntityAirJumpsEncoded    = 0x29C;
inline constexpr std::uintptr_t EntityMoveLockU1zEncoded = 0x28;
inline constexpr std::uintptr_t EntityMoveLockS61        = 0x68;
inline constexpr std::uintptr_t EntityMoveLockR3s        = 0x80;
inline constexpr std::uintptr_t EntityPostDashStartMs    = 0x18C;
inline constexpr std::uintptr_t EntityInputController    = 0x388;
inline constexpr std::uintptr_t EntityGraphicsWrapper    = 0x440;
inline constexpr std::uintptr_t EntityGameBackref        = 0x518;

// Hero / Legend (se mantiene 0x3E8 en Entity, HeroLegendId 0x48)
inline constexpr std::uintptr_t EntityLegend  = 0x3E8;
inline constexpr std::uintptr_t HeroLegendId  = 0x48;

// ============================================================================
//  Position Vector (NumberVector)
// ============================================================================
inline constexpr std::uintptr_t PositionStoreNumberVector = 0x20;
inline constexpr std::uintptr_t NumberVectorBacking       = 0x38;
inline constexpr std::uintptr_t NumberVectorLength        = 0x48;
inline constexpr std::uintptr_t NumberVectorValuesOffset  = 0x08;

// ============================================================================
//  Combat — PowerHandler / ActivePower / PowerType
//  Fuente: combat_fields.rs
// ============================================================================
inline constexpr std::uintptr_t PowerHandlerActivePower        = 0xE8;
inline constexpr std::uintptr_t PowerHandlerHeldItem           = 0xD0;
inline constexpr std::uintptr_t HeldItemType                   = 0x48;

inline constexpr std::uintptr_t ActivePowerType                = 0xE8;
inline constexpr std::uintptr_t ActivePowerStartFrame          = 0x74;
inline constexpr std::uintptr_t ActivePowerEndFrame            = 0x7C;
inline constexpr std::uintptr_t ActivePowerCastIndex           = 0xB4;
inline constexpr std::uintptr_t ActivePowerFlags               = 0x8C;
inline constexpr std::uintptr_t ActivePowerNextCastFrame       = 0xA0;

// PowerType internal (necesario para power_id)
// NOTA: POWER_ID_OFFSET no aparecía en el grep; en builds previas
// solía ser 0x24. Verifica en combat_fields.rs si es otro valor.
inline constexpr std::uintptr_t PowerTypePowerId               = 0x24;

// ============================================================================
//  GameType / Manager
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
//  Offsets que el bot usaba antes y quedan obsoletos / no aplican.
//  Se dejan a 0 para que ReadBoundedInt los ignore (lectura falla).
// ============================================================================
inline constexpr std::uintptr_t EntityDead            = 0x000;
inline constexpr std::uintptr_t EntityEdgeState       = 0x000;
inline constexpr std::uintptr_t EntityStocks          = 0x000;
inline constexpr std::uintptr_t EntityRecoveryOptions = 0x000;
inline constexpr std::uintptr_t EntityKnockedBack     = 0x000;
inline constexpr std::uintptr_t EntityLocalMarker     = 0x000;
inline constexpr std::uintptr_t EntityAttacking       = 0x000;
inline constexpr std::uintptr_t EntityCurrentWeapon   = 0x000;
inline constexpr std::uintptr_t WeaponCurrent         = 0x000;
inline constexpr std::uintptr_t WeaponId              = 0x000;

}  // namespace xpe::internal::offsets
