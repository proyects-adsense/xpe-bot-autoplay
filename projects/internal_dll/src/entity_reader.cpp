#include "xpe_internal/entity_reader.h"

#include "xpe_internal/offsets.h"
#include "xpe_internal/safe_read.h"
#include "xpe_internal/schema_cache.h"

#include <Windows.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <limits>
#include <utility>

namespace xpe::internal {
namespace {

std::atomic<int> g_chainFails{0};
std::atomic<int> g_readFails{0};
constexpr int kDriftThreshold = 60;

bool IsWorldPosition(const Vec2& position) noexcept {
    return std::isfinite(position.x) && std::isfinite(position.y) &&
           position.x > -5000.0 && position.x < 5000.0 &&
           position.y > -5000.0 && position.y < 5000.0;
}

const char* WeaponName(int id) {
    switch (id) {
        case 1:  return "Base";
        case 3:  return "Sword";
        case 4:  return "Hammer";
        case 5:  return "Lance";
        case 6:  return "Pistol";
        case 7:  return "Spear";
        case 8:  return "Katar";
        case 9:  return "Axe";
        case 10: return "Bow";
        case 11: return "Fists";
        case 12: return "Scythe";
        case 13: return "Cannon";
        case 14: return "Orb";
        case 16: return "Greatsword";
        default: return nullptr;
    }
}

int NormalizeWeapon(std::uint32_t raw) {
    switch (raw) {
        case 0x3C8A: return 1;
        case 0x4077: return 6;
        case 0x448D: return 3;
        case 0x4EEB: return 5;
        case 0x5325: return 4;
        case 0x62CD: return 7;
        case 0x66C6: return 8;
        case 0x6BFD: return 10;
        case 0x717E: return 9;
        case 0x76D9: return 11;
        case 0x8450: return 12;
        case 0x8D0D: return 13;
        case 0x9257: return 14;
        case 0xAD36: return 16;
        case 0:      return 1;
        default:     return raw <= 32 ? static_cast<int>(raw) : 0;
    }
}

bool HasEntity(const std::vector<std::uintptr_t>& entities, std::uintptr_t entity) {
    return std::find(entities.begin(), entities.end(), entity) != entities.end();
}

bool IsLocalMarker(int marker) noexcept {
    return marker == 9 || marker == 41;
}

bool IsConfirmedOpponent(const Actor& actor) {
    return actor.valid && actor.hasLegend && actor.weaponKnown &&
           !IsLocalMarker(actor.localMarker);
}

bool ReadBoundedInt(std::uintptr_t address, int low, int high, int& output) {
    int value = 0;
    if (!safe::Read(address, value) || value < low || value > high) return false;
    output = value;
    return true;
}

SchemaStatus BuildSchemaStatus() {
    using namespace schema;
    const auto ui = Cache::Instance().Snapshot();
    SchemaStatus s;
    s.resolved = ui.status == Status::Ready || ui.status == Status::Partial;
    s.stale = ui.status == Status::Stale;
    s.lastRefreshMs = ui.lastRefreshMs;
    s.durationMs = ui.refreshDurationMs;
    s.message = ui.message;
    s.matchedCritical = ui.verification.matchedCritical;
    s.totalCritical = ui.verification.totalCritical;
    s.missingSignatures = ui.verification.missingSignatures;
    s.verified = s.resolved && s.totalCritical > 0 &&
                 s.matchedCritical * 100 >= s.totalCritical * 80;

    switch (ui.status) {
        case Status::NotRun:   s.statusLabel = "not-run"; break;
        case Status::Scanning: s.statusLabel = "scanning"; break;
        case Status::Ready:    s.statusLabel = "ready"; break;
        case Status::Stale:    s.statusLabel = "stale"; break;
        case Status::Failed:   s.statusLabel = "failed"; break;
        case Status::Partial:  s.statusLabel = "partial"; break;
    }
    return s;
}

}  // namespace

bool EntityReader::ReadWorldPosition(std::uintptr_t entity, Vec2& position) const {
    position = {};
    if (!safe::IsLikelyPointer(entity)) return false;
    std::uintptr_t display = 0;
    if (!safe::ReadPointer(entity + offsets::EntityDisplayCache, display)) return false;
    if (!safe::Read(display + offsets::DisplayCacheX, position.x) ||
        !safe::Read(display + offsets::DisplayCacheY, position.y)) {
        position = {};
        return false;
    }
    return IsWorldPosition(position);
}

bool EntityReader::ReadActor(std::uintptr_t entity, Actor& actor) const {
    actor = {};
    if (!safe::IsLikelyPointer(entity)) return false;
    if (!ReadWorldPosition(entity, actor.position)) return false;

    std::uint8_t facing = 0;
    std::uint32_t localMarker = 0;
    if (!safe::Read(entity + offsets::EntityFacing, facing) ||
        !safe::Read(entity + offsets::EntityLocalMarker, localMarker) ||
        !safe::Read(entity + offsets::EntityDamage, actor.damage)) {
        return false;
    }
    if (facing > 1 || !std::isfinite(actor.damage) ||
        actor.damage < 0.0 || actor.damage > 1000.0) {
        return false;
    }

    actor.entity = entity;
    actor.facing = static_cast<int>(facing);
    actor.facingKnown = true;
    actor.localMarker = static_cast<int>(localMarker);
    actor.damageKnown = true;
    actor.localMarkerKnown = true;

    int optional = 0;
    if (ReadBoundedInt(entity + offsets::EntityAirborne, 0, 1, optional)) {
        actor.airborne = optional; actor.airborneKnown = true;
    }
    if (ReadBoundedInt(entity + offsets::EntityDash, 0, 100000, optional)) {
        actor.dashing = optional; actor.dashingKnown = true;
    }
    if (ReadBoundedInt(entity + offsets::EntityStun, 0, 100000, optional)) {
        actor.stun = optional; actor.stunKnown = true;
    }
    if (ReadBoundedInt(entity + offsets::EntityDead, 0, 1, optional)) {
        actor.dead = optional; actor.deadKnown = true;
    }
    if (ReadBoundedInt(entity + offsets::EntityEdgeState, 0, 1, optional)) {
        actor.edgeState = optional; actor.edgeStateKnown = true;
    }
    if (ReadBoundedInt(entity + offsets::EntityStocks, 0, 10, optional)) {
        actor.stocks = optional; actor.stocksKnown = true;
    }
    if (ReadBoundedInt(entity + offsets::EntityRecoveryOptions, 0, 100000, optional)) {
        actor.recoveryOptions = optional; actor.recoveryOptionsKnown = true;
    }
    if (ReadBoundedInt(entity + offsets::EntityKnockedBack, 0, 1, optional)) {
        actor.knockedBack = optional; actor.knockedBackKnown = true;
    }

    if (safe::Read(entity + offsets::EntityAttacking, actor.attacking)) {
        actor.attackingKnown = actor.attacking <= 1;
        if (!actor.attackingKnown) actor.attacking = 0;
    }

    std::uintptr_t legend = 0;
    if (safe::ReadPointer(entity + offsets::EntityLegend, legend)) {
        std::uint32_t legendId = 0;
        if (safe::Read(legend + offsets::HeroLegendId, legendId) &&
            legendId > 0 && legendId < 1000) {
            actor.legendId = static_cast<int>(legendId);
            actor.hasLegend = true;
        }
    }

    // ========================================================================
    //  COMBAT — PowerID chain (Entity -> PowerHandler -> ActivePower -> PowerType)
    // ========================================================================
    if constexpr (offsets::EntityPowerHandler != 0x000 &&
                  offsets::PowerHandlerActivePower != 0x000 &&
                  offsets::ActivePowerType != 0x000) {
        std::uintptr_t powerHandler = 0;
        if (safe::ReadPointer(entity + offsets::EntityPowerHandler, powerHandler)) {
            std::uintptr_t activePower = 0;
            if (safe::ReadPointer(powerHandler + offsets::PowerHandlerActivePower, activePower)) {
                std::uint32_t powerType = 0;
                if (safe::Read(activePower + offsets::ActivePowerType, powerType) &&
                    powerType > 0 && powerType < 5000) {
                    actor.attackId = static_cast<int>(powerType);
                    actor.attackIdKnown = true;
                }
                if constexpr (offsets::ActivePowerStartFrame != 0x000) {
                    int frame = 0;
                    if (safe::Read(activePower + offsets::ActivePowerStartFrame, frame) &&
                        frame >= 0 && frame <= 100) {
                        actor.attackFrame = frame;
                        actor.attackFrameKnown = true;
                    }
                }
            }
        }
    }

    // ========================================================================
    //  EntityLayout — timers y contadores exactos (pendientes de OFFSETS.md)
    // ========================================================================
    if constexpr (offsets::EntityAttackFrame != 0x000) {
        int frame = 0;
        if (safe::Read(entity + offsets::EntityAttackFrame, frame) &&
            frame >= 0 && frame <= 100) {
            actor.attackFrame = frame;
            actor.attackFrameKnown = true;
        }
    }

    if constexpr (offsets::EntityHitstun != 0x000) {
        int hitstun = 0;
        if (safe::Read(entity + offsets::EntityHitstun, hitstun) &&
            hitstun >= 0 && hitstun <= 500) {
            actor.hitstun = hitstun;
            actor.hitstunKnown = true;
        }
    }

    if constexpr (offsets::EntityDodgeAvailable != 0x000) {
        int dodgeAvail = 0;
        if (safe::Read(entity + offsets::EntityDodgeAvailable, dodgeAvail) &&
            dodgeAvail >= 0 && dodgeAvail <= 100) {
            actor.dodgeAvailable = dodgeAvail;
            actor.dodgeAvailableKnown = true;
        }
    }

    if constexpr (offsets::EntityJumpsRemaining != 0x000) {
        int jumps = 0;
        if (safe::Read(entity + offsets::EntityJumpsRemaining, jumps) &&
            jumps >= 0 && jumps <= 10) {
            actor.jumpsRemaining = jumps;
            actor.jumpsRemainingKnown = true;
        }
    }

    if constexpr (offsets::EntityDodgeLockTimer != 0x000) {
        int lock = 0;
        if (safe::Read(entity + offsets::EntityDodgeLockTimer, lock) &&
            lock >= 0 && lock <= 300) {
            actor.dodgeLockTimer = lock;
            actor.dodgeLockKnown = true;
        }
    }

    // ========================================================================
    //  InputController — predicción de intenciones (avanzado)
    // ========================================================================
    if constexpr (offsets::InputControllerPointer != 0x000 &&
                  offsets::InputControllerMaskDown != 0x000) {
        std::uintptr_t inputCtrl = 0;
        if (safe::ReadPointer(entity + offsets::InputControllerPointer, inputCtrl)) {
            std::uint32_t downMask = 0;
            if (safe::Read(inputCtrl + offsets::InputControllerMaskDown, downMask)) {
                actor.input.committedMask = downMask;
                actor.input.hasIntent = (downMask != 0);
                // Urgencia: cuántas teclas están pulsadas
                int bitCount = 0;
                std::uint32_t tmp = downMask;
                while (tmp) { bitCount += (tmp & 1); tmp >>= 1; }
                actor.input.urgency = std::min(1.0f, bitCount / 4.0f);
            }
            if constexpr (offsets::InputControllerMaskAction != 0x000) {
                std::uint32_t actionMask = 0;
                if (safe::Read(inputCtrl + offsets::InputControllerMaskAction, actionMask)) {
                    actor.input.cookedMask = actionMask;
                }
            }
        }
    }

    // ========================================================================
    //  Weapon chain
    // ========================================================================
    std::uintptr_t weapon = 0;
    if (safe::ReadPointer(entity + offsets::EntityCurrentWeapon, weapon)) {
        std::uintptr_t currentWeapon = 0;
        std::uint32_t weaponRaw = 0;
        if (safe::ReadPointer(weapon + offsets::WeaponCurrent, currentWeapon) &&
            safe::Read(currentWeapon + offsets::WeaponId, weaponRaw)) {
            actor.weaponTypeId = NormalizeWeapon(weaponRaw);
            actor.weaponKnown = WeaponName(actor.weaponTypeId) != nullptr;
        }
    }

    if (!std::isfinite(actor.damage) || actor.damage < 0.0 || actor.damage > 1000.0)
        return false;
    actor.valid = true;
    return true;
}

bool EntityReader::TryVector(EntityListSnapshot& snapshot, std::uintptr_t header,
                             std::uint32_t count, std::uintptr_t entries,
                             const char* layout) const {
    header = safe::UntagAtom(header);
    if (!safe::IsLikelyPointer(header) || !safe::IsLikelyPointer(entries) ||
        count == 0 || count > offsets::MaxEntities) return false;

    std::vector<std::uintptr_t> found;
    std::uint32_t rejected = 0;
    std::uintptr_t firstRaw = 0;
    std::uintptr_t firstEntity = 0;
    found.reserve(count);

    for (std::uint32_t i = 0; i < count; ++i) {
        std::uintptr_t raw = 0;
        if (!safe::Read(entries + static_cast<std::uintptr_t>(i) * 8, raw)) {
            ++rejected; continue;
        }
        if (!firstRaw) firstRaw = raw;
        const std::uintptr_t entity = safe::UntagAtom(raw);
        if (!safe::IsLikelyPointer(entity)) { ++rejected; continue; }
        if (!firstEntity) firstEntity = entity;
        Actor actor;
        if (!ReadActor(entity, actor)) { ++rejected; continue; }
        if (!HasEntity(found, entity)) found.push_back(entity);
    }

    if (found.empty() || found.size() <= snapshot.entities.size()) {
        if (snapshot.count == 0 || found.size() > snapshot.validEntries) {
            snapshot.header = header;
            snapshot.entries = entries;
            snapshot.firstRawAtom = firstRaw;
            snapshot.firstEntity = firstEntity;
            snapshot.count = count;
            snapshot.scanned = count;
            snapshot.validEntries = static_cast<std::uint32_t>(found.size());
            snapshot.rejectedEntries = rejected;
            snapshot.layout = layout;
        }
        return false;
    }

    snapshot.entities = std::move(found);
    snapshot.header = header;
    snapshot.entries = entries;
    snapshot.firstRawAtom = firstRaw;
    snapshot.firstEntity = firstEntity;
    snapshot.count = count;
    snapshot.scanned = count;
    snapshot.validEntries = static_cast<std::uint32_t>(snapshot.entities.size());
    snapshot.rejectedEntries = rejected;
    snapshot.layout = layout;
    return true;
}

void EntityReader::TryHeader(EntityListSnapshot& snapshot, std::uintptr_t header) const {
    header = safe::UntagAtom(header);
    if (!safe::IsLikelyPointer(header)) return;

    std::uint32_t count0 = 0;
    if (safe::Read(header + offsets::HeaderCount0, count0)) {
        TryVector(snapshot, header, count0, header + offsets::HeaderData0,
                  "inline+0x10/count+0x08");
    }
    std::uint32_t count1 = 0;
    if (safe::Read(header + offsets::HeaderCount1, count1)) {
        TryVector(snapshot, header, count1, header + offsets::HeaderData1,
                  "inline+0x18/count+0x10");
    }
    std::uintptr_t data = 0;
    if (safe::ReadPointer(header, data) && count0 != 0) {
        TryVector(snapshot, header, count0, data, "indirect/count+0x08");
    }
    std::uintptr_t vectorData = 0;
    std::uint32_t vectorLength = 0;
    if (safe::Read(header + offsets::VectorData, vectorData) &&
        safe::Read(header + offsets::VectorLength, vectorLength)) {
        vectorData = safe::UntagAtom(vectorData);
        if (safe::IsLikelyPointer(vectorData)) {
            TryVector(snapshot, header, vectorLength, vectorData,
                      "vector-object data+0x38/length+0x48");
            TryVector(snapshot, header, vectorLength,
                      vectorData + offsets::AtomDataOffset,
                      "vector-object data+0x38+0x10/length+0x48");
        }
        TryVector(snapshot, header, vectorLength,
                  header + offsets::AtomDataOffset, "header+0x10/length+0x48");
    }
}

void EntityReader::TryManagerLocal(EntityListSnapshot& snapshot,
                                    std::uintptr_t manager) const {
    manager = safe::UntagAtom(manager);
    if (!safe::IsLikelyPointer(manager)) return;
    std::uintptr_t local = 0;
    if (!safe::ReadPointer(manager + offsets::ManagerLocalEntity, local)) return;
    Actor actor;
    if (ReadActor(local, actor)) snapshot.localEntity = local;
}

RuntimeSnapshot EntityReader::Read() const {
    RuntimeSnapshot runtime;
    runtime.schema = BuildSchemaStatus();

    EntityListSnapshot& snapshot = runtime.entityList;
    snapshot.status = "air-module-missing";
    snapshot.airBase = reinterpret_cast<std::uintptr_t>(GetModuleHandleA("Adobe AIR.dll"));
    if (!snapshot.airBase) {
        g_chainFails.fetch_add(1);
        runtime.consecutiveChainFails = g_chainFails.load();
        runtime.staticRootLikelyStale = g_chainFails.load() >= kDriftThreshold;
        return runtime;
    }

    snapshot.staticRoot = snapshot.airBase + offsets::StaticRootRva;
    std::uintptr_t rootRaw = 0;
    if (!safe::Read(snapshot.staticRoot, rootRaw)) {
        snapshot.status = "root-read-failed";
        g_chainFails.fetch_add(1);
        runtime.consecutiveChainFails = g_chainFails.load();
        runtime.staticRootLikelyStale = g_chainFails.load() >= kDriftThreshold;
        return runtime;
    }
    snapshot.rootRawAtom = rootRaw;
    std::uintptr_t address = safe::UntagAtom(rootRaw);
    if (!safe::IsLikelyPointer(address)) {
        snapshot.status = "root-null-or-not-pointer";
        g_chainFails.fetch_add(1);
        runtime.consecutiveChainFails = g_chainFails.load();
        runtime.staticRootLikelyStale = g_chainFails.load() >= kDriftThreshold;
        return runtime;
    }

    for (std::size_t i = 0; i + 1 < offsets::StaticChain.size(); ++i) {
        std::uintptr_t raw = 0;
        if (!safe::Read(address + offsets::StaticChain[i], raw)) {
            snapshot.chainFailedAt = static_cast<int>(i);
            snapshot.status = "pointer-chain-read-failed";
            g_chainFails.fetch_add(1);
            runtime.consecutiveChainFails = g_chainFails.load();
            runtime.staticRootLikelyStale = g_chainFails.load() >= kDriftThreshold;
            return runtime;
        }
        address = safe::UntagAtom(raw);
        if (!safe::IsLikelyPointer(address)) {
            snapshot.chainFailedAt = static_cast<int>(i);
            snapshot.status = "pointer-chain-value-invalid";
            g_chainFails.fetch_add(1);
            runtime.consecutiveChainFails = g_chainFails.load();
            runtime.staticRootLikelyStale = g_chainFails.load() >= kDriftThreshold;
            return runtime;
        }
    }
    g_chainFails.store(0);

    const std::uintptr_t chainFinal = address + offsets::StaticChain.back();
    snapshot.chainOwner = address;
    snapshot.chainFinal = chainFinal;

    TryManagerLocal(snapshot, address);
    TryManagerLocal(snapshot, chainFinal);
    TryHeader(snapshot, chainFinal);
    std::uintptr_t candidate = 0;
    if (safe::Read(chainFinal, candidate)) TryHeader(snapshot, candidate);
    if (safe::Read(chainFinal + offsets::ManagerEntityVector, candidate))
        TryHeader(snapshot, candidate);
    if (safe::Read(chainFinal + offsets::ManagerLocalEntity, candidate))
        TryHeader(snapshot, candidate);
    TryHeader(snapshot, chainFinal + offsets::ManagerEntityVector);

    if (snapshot.entities.empty()) {
        snapshot.status = snapshot.count != 0
            ? "vector-candidate-no-valid-entity"
            : "chain-resolved-no-vector";
        g_readFails.fetch_add(1);
        runtime.consecutiveReadFails = g_readFails.load();
        runtime.offsetsDriftDetected = g_readFails.load() >= kDriftThreshold;
        return runtime;
    }

    snapshot.status = "entity-list-valid";
    runtime.actors.reserve(snapshot.entities.size());
    for (const auto entity : snapshot.entities) {
        Actor actor;
        if (ReadActor(entity, actor)) runtime.actors.push_back(actor);
    }

    Actor local;
    int localMatches = 0;
    if (snapshot.localEntity) {
        for (const Actor& actor : runtime.actors) {
            if (actor.entity == snapshot.localEntity) {
                local = actor; ++localMatches;
            }
        }
    }
    if (localMatches != 1 || !local.hasLegend) {
        local = {}; localMatches = 0;
        for (const Actor& actor : runtime.actors) {
            if (IsLocalMarker(actor.localMarker) && actor.hasLegend) {
                local = actor; ++localMatches;
            }
        }
    }
    if (localMatches == 1 && local.valid && local.hasLegend) {
        runtime.you = local;
        runtime.haveYou = true;
    }

    if (runtime.haveYou) {
        double bestDistance = std::numeric_limits<double>::max();
        for (const Actor& actor : runtime.actors) {
            if (actor.entity == runtime.you.entity) continue;
            if (!IsConfirmedOpponent(actor)) continue;
            const double dx = actor.position.x - runtime.you.position.x;
            const double dy = actor.position.y - runtime.you.position.y;
            const double distance = dx * dx + dy * dy;
            if (distance < bestDistance) {
                bestDistance = distance;
                runtime.enemy = actor;
                runtime.haveEnemy = true;
            }
        }
    }

    runtime.runtimeConfirmed = runtime.haveYou && runtime.haveEnemy &&
        snapshot.status == "entity-list-valid" &&
        runtime.you.valid && runtime.enemy.valid &&
        IsWorldPosition(runtime.you.position) &&
        IsWorldPosition(runtime.enemy.position);

    if (runtime.haveYou && runtime.haveEnemy) g_readFails.store(0);

    return runtime;
}

}  // namespace xpe::internal
