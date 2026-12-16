#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace xpe::internal::offsets {

// --- AIR runtime ---
// GCHeapSlotRva viene del dumper (offsets de AIR).
// Si Adobe AIR actualiza, este valor cambia → resolver pasa a FAILED.
inline constexpr std::uintptr_t GCHeapSlotRva = 0x01218E08;

// StaticRootRva: RVA dentro de Adobe AIR.dll para la cadena de entidades.
// No verificable por el schema (es data, no field offset).
inline constexpr std::uintptr_t StaticRootRva = 0x01218FF0;
inline constexpr std::array<std::uintptr_t, 5> StaticChain = {
    0x078, 0x0D8, 0x3A8, 0x360, 0x038
};

// --- Entity field offsets (semánticos, comunidad) ---
// Verificables por el schema vía reverse-lookup por runtime_offset.
inline constexpr std::uintptr_t EntityDisplayCache   = 0x4C8;
inline constexpr std::uintptr_t DisplayCacheY        = 0x140;
inline constexpr std::uintptr_t DisplayCacheX        = 0x148;
inline constexpr std::uintptr_t EntityFacing         = 0x118;
inline constexpr std::uintptr_t EntityAirborne       = 0x134;
inline constexpr std::uintptr_t EntityDash           = 0x1AC;
inline constexpr std::uintptr_t EntityStun           = 0x180;
inline constexpr std::uintptr_t EntityDead           = 0x264;
inline constexpr std::uintptr_t EntityEdgeState      = 0x154;
inline constexpr std::uintptr_t EntityStocks         = 0x2A4;
inline constexpr std::uintptr_t EntityRecoveryOptions = 0x220;
inline constexpr std::uintptr_t EntityKnockedBack    = 0x08C;
inline constexpr std::uintptr_t EntityLocalMarker    = 0x26C;
inline constexpr std::uintptr_t EntityDamage         = 0x5D8;
inline constexpr std::uintptr_t EntityLegend         = 0x3E8;
inline constexpr std::uintptr_t HeroLegendId         = 0x48;
inline constexpr std::uintptr_t EntityAttacking      = 0x0A0;
inline constexpr std::uintptr_t EntityCurrentWeapon  = 0x2C0;
inline constexpr std::uintptr_t WeaponCurrent        = 0x44;
inline constexpr std::uintptr_t WeaponId             = 0x08;

// --- Manager/List layout (verificables por schema) ---
inline constexpr std::uintptr_t ManagerEntityVector  = 0x598;
inline constexpr std::uintptr_t ManagerLocalEntity   = 0x620;
inline constexpr std::uintptr_t HeaderCount0         = 0x008;
inline constexpr std::uintptr_t HeaderData0          = 0x010;
inline constexpr std::uintptr_t HeaderCount1         = 0x010;
inline constexpr std::uintptr_t HeaderData1          = 0x018;
inline constexpr std::uintptr_t VectorData           = 0x038;
inline constexpr std::uintptr_t VectorLength         = 0x048;
inline constexpr std::uintptr_t AtomDataOffset       = 0x010;
inline constexpr std::size_t    MaxEntities          = 128;

// --- Firmas de verificación (usadas por schema_resolver y entity_reader) ---
struct CriticalOffset {
    const char* semantic;
    std::uintptr_t value;
};

inline constexpr CriticalOffset kCriticalOffsets[] = {
    { "EntityFacing",        EntityFacing },
    { "EntityDamage",        EntityDamage },
    { "EntityDisplayCache",  EntityDisplayCache },
    { "EntityAttacking",     EntityAttacking },
    { "EntityAirborne",      EntityAirborne },
    { "EntityDead",          EntityDead },
    { "EntityStocks",        EntityStocks },
    { "EntityLegend",        EntityLegend },
    { "EntityCurrentWeapon", EntityCurrentWeapon },
    { "EntityLocalMarker",   EntityLocalMarker },
    { "EntityKnockedBack",   EntityKnockedBack },
};

}  // namespace xpe::internal::offsets
