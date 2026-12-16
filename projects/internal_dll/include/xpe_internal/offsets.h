#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace xpe::internal::offsets {

// ============================================================================
//  AIR runtime — from dumper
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
//  CRITICAL OFFSETS FOR COMBAT — FILL THESE TO ENABLE BOT PLAY
//  ============================================================================
//
//  These 6 offsets are currently 0x000 (placeholder = disabled). The
//  entity_reader.cpp has compile-time guards `if (offset != 0)` so the
//  bot runs in observe-only mode until you fill these in.
//
//  Once you set them to real values, the bot automatically starts playing:
//    - attackId, attackFrame, hitstun, dodgeAvailable, jumpsRemaining
//      will be populated in each Actor
//    - ComboEngine, CounterEngine, MobilityEngine, OffstageEngine will
//      start producing eligible=true
//    - InputEmitter will start emitting real keystrokes
//
//  WHERE TO GET THE VALUES:
//    - EntityPhysObject      : pointer field inside Entity → PhysObject
//    - PhysObjectPowerID     : uint32 field inside PhysObject = PowerID
//    - EntityAttackFrame     : int field inside Entity (current attack frame)
//    - EntityHitstun         : int field inside Entity (remaining hitstun)
//    - EntityDodgeAvailable  : int field inside Entity (>0 = dodge usable)
//    - EntityJumpsRemaining  : int field inside Entity (jumps left)
//
//  NOTE: offset 0x000 is reserved as "not set". None of these fields live at
//  offset 0 in the runtime layout (they're mid-struct fields), so 0 is safe
//  as a sentinel.

inline constexpr std::uintptr_t EntityPhysObject     = 0x000;  // TODO: fill
inline constexpr std::uintptr_t PhysObjectPowerID    = 0x000;  // TODO: fill
inline constexpr std::uintptr_t EntityAttackFrame    = 0x000;  // TODO: fill
inline constexpr std::uintptr_t EntityHitstun        = 0x000;  // TODO: fill
inline constexpr std::uintptr_t EntityDodgeAvailable = 0x000;  // TODO: fill
inline constexpr std::uintptr_t EntityJumpsRemaining = 0x000;  // TODO: fill

}  // namespace xpe::internal::offsets
