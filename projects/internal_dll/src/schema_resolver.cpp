#include "xpe_internal/schema_resolver.h"
#include "xpe_internal/schema_cache.h"
#include "xpe_internal/offsets.h"
#include "xpe_internal/safe_read.h"

#include <Windows.h>
#include <cstdio>
#include <cstring>
#include <string>
#include <unordered_set>
#include <vector>

namespace xpe::internal::schema {
namespace {

// ============================================================================
//  AVM runtime offsets (from dumper)
// ============================================================================
namespace EngineOff {
    constexpr std::uintptr_t GCHeapCollectors = 0xA688;
    constexpr std::uintptr_t GCToAvmCore      = 0x870;
    constexpr std::uintptr_t CoreLivePools    = 0x78;
    constexpr std::uintptr_t NodeNext         = 0x38;
    constexpr std::uintptr_t NodeWeakPool     = 0x40;
    constexpr std::uintptr_t WeakRefObject    = 0x00;
    constexpr std::uintptr_t PoolCore         = 0x08;
    constexpr std::uintptr_t PoolClasses      = 0x140;
}

namespace AvmStringOff {
    constexpr std::uintptr_t DependentOffset = 0x08;
    constexpr std::uintptr_t Data            = 0x10;
    constexpr std::uintptr_t Master          = 0x18;
    constexpr std::uintptr_t Metadata        = 0x20;
}

namespace TraitsOff {
    constexpr std::uintptr_t ITraits   = 0x80;
    constexpr std::uintptr_t Namespace = 0x88;
    constexpr std::uintptr_t Name      = 0x90;
}

namespace NamespaceOff {
    constexpr std::uintptr_t UriAndType = 0x18;
    constexpr std::uintptr_t TypeMask   = 0x7;
}

namespace TraitsBindingsOff {
    constexpr std::uintptr_t Owner       = 0x10;
    constexpr std::uintptr_t Bindings    = 0x20;
    constexpr std::uintptr_t SlotCount   = 0x28;
    constexpr std::uintptr_t MethodCount = 0x2C;
    constexpr std::uintptr_t SlotInfo0   = 0x38;
    constexpr std::uintptr_t SlotStride  = 0x10;
}

namespace MultinameHashtableOff {
    constexpr std::uintptr_t Quads      = 0x08;
    constexpr std::uintptr_t Size       = 0x10;
    constexpr std::uintptr_t NumQuads   = 0x14;
    constexpr std::uintptr_t QuadArray  = 0x10;
    constexpr std::uintptr_t QuadStride = 0x20;
}

struct BasicListView {
    std::uint32_t count;
    std::uint32_t capacity;
    std::uintptr_t items;
    std::uint32_t iteratorCount;
    bool holes;
    std::uint8_t padding[3];
    std::uint32_t cursor;
};
static_assert(sizeof(BasicListView) == 0x20);

// ============================================================================
//  Safe memory helpers
// ============================================================================
bool ReadBytes(std::uintptr_t addr, void* out, std::size_t len) noexcept {
    if (!addr || !out || !len) return false;
    __try {
        std::memcpy(out, reinterpret_cast<const void*>(addr), len);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool IsReadablePointer(std::uintptr_t address, std::size_t bytes = 1) noexcept {
    if (!safe::IsLikelyPointer(address) || bytes == 0) return false;
    MEMORY_BASIC_INFORMATION mbi{};
    if (!VirtualQuery(reinterpret_cast<LPCVOID>(address), &mbi, sizeof(mbi)))
        return false;
    if (mbi.State != MEM_COMMIT ||
        (mbi.Protect & PAGE_GUARD) || (mbi.Protect & PAGE_NOACCESS))
        return false;
    const auto base = reinterpret_cast<std::uintptr_t>(mbi.BaseAddress);
    const auto end = base + mbi.RegionSize;
    if (end < base || address > end) return false;
    return bytes <= end - address;
}

// ============================================================================
//  AVM string / namespace / traits readers
// ============================================================================
bool ResolveAvmString8Data(std::uintptr_t stringObject,
                           std::uintptr_t& resolvedData,
                           std::uint32_t depth = 0) {
    resolvedData = 0;
    if (!stringObject || depth >= 8) return false;
    std::uint64_t offsetRaw = 0;
    std::uintptr_t directData = 0;
    std::uintptr_t master = 0;
    if (!safe::Read(stringObject + AvmStringOff::DependentOffset, offsetRaw) ||
        !safe::Read(stringObject + AvmStringOff::Data, directData) ||
        !safe::Read(stringObject + AvmStringOff::Master, master))
        return false;
    if (directData && IsReadablePointer(directData)) {
        resolvedData = directData;
        return true;
    }
    if (!IsReadablePointer(master)) return false;
    std::uintptr_t masterData = 0;
    if (!ResolveAvmString8Data(master, masterData, depth + 1)) return false;
    const auto offset = static_cast<std::uintptr_t>(
        static_cast<std::uint32_t>(offsetRaw & 0xFFFFFFFFull));
    const auto candidate = masterData + offset;
    if (candidate < masterData || !IsReadablePointer(candidate)) return false;
    resolvedData = candidate;
    return true;
}

bool ReadAvmString8(std::uintptr_t stringObject, std::string& output) {
    output.clear();
    if (!stringObject) return false;
    std::uint64_t metadata = 0;
    if (!safe::Read(stringObject + AvmStringOff::Metadata, metadata)) return false;
    const auto length = static_cast<std::uint32_t>(metadata & 0xFFFFFFFFull);
    constexpr std::uint32_t kMax = 1024 * 1024;
    if (length > kMax) return false;
    if (!length) return true;
    std::uintptr_t data = 0;
    if (!ResolveAvmString8Data(stringObject, data) ||
        !IsReadablePointer(data, length))
        return false;
    std::vector<char> buffer(length);
    if (!ReadBytes(data, buffer.data(), length)) return false;
    output.assign(buffer.begin(), buffer.end());
    return true;
}

bool ReadNamespace(std::uintptr_t nsObject, std::string& uri) {
    uri.clear();
    if (!nsObject) return true;
    std::uintptr_t tagged = 0;
    if (!safe::Read(nsObject + NamespaceOff::UriAndType, tagged)) return false;
    const auto uriString = tagged & ~NamespaceOff::TypeMask;
    if (!uriString) return true;
    return ReadAvmString8(uriString, uri);
}

bool ReadTraitsQualifiedName(std::uintptr_t traits, std::string& out) {
    out.clear();
    std::uintptr_t nameObj = 0, nsObj = 0;
    if (!safe::Read(traits + TraitsOff::Name, nameObj) || !nameObj ||
        !safe::Read(traits + TraitsOff::Namespace, nsObj))
        return false;
    std::string name, ns;
    if (!ReadAvmString8(nameObj, name)) return false;
    if (!ReadNamespace(nsObj, ns)) ns.clear();
    out = ns.empty() ? name : (ns + "::" + name);
    return true;
}

bool ValidateTraitsBindings(std::uintptr_t tb, std::uintptr_t ownerTraits) {
    if (!IsReadablePointer(tb, 0x38)) return false;
    std::uintptr_t vtable = 0, owner = 0, bindings = 0;
    std::uint32_t slotCount = 0, methodCount = 0;
    if (!safe::Read(tb + 0x00, vtable) ||
        !safe::Read(tb + TraitsBindingsOff::Owner, owner) ||
        !safe::Read(tb + TraitsBindingsOff::Bindings, bindings) ||
        !safe::Read(tb + TraitsBindingsOff::SlotCount, slotCount) ||
        !safe::Read(tb + TraitsBindingsOff::MethodCount, methodCount))
        return false;
    if (owner != ownerTraits) return false;
    if (slotCount > 0x10000 || methodCount > 0x10000) return false;
    if (bindings && !IsReadablePointer(bindings)) return false;
    return true;
}

bool ResolveCachedTraitsBindings(std::uintptr_t traits, std::uintptr_t& tb) {
    tb = 0;
    std::uintptr_t cache = 0;
    if (!safe::Read(traits + 0xC8, cache) || !cache) return false;
    if (ValidateTraitsBindings(cache, traits)) { tb = cache; return true; }
    std::uintptr_t object = 0;
    if (!safe::Read(cache + EngineOff::WeakRefObject, object) ||
        !ValidateTraitsBindings(object, traits))
        return false;
    tb = object;
    return true;
}

bool ReadBindingTableHeader(std::uintptr_t tb, std::uintptr_t& quadContainer,
                            std::uint32_t& size, std::uint32_t& numQuads) {
    quadContainer = 0; size = 0; numQuads = 0;
    std::uintptr_t hashtable = 0;
    if (!safe::Read(tb + TraitsBindingsOff::Bindings, hashtable) ||
        !IsReadablePointer(hashtable))
        return false;
    if (!safe::Read(hashtable + MultinameHashtableOff::Quads, quadContainer) ||
        !safe::Read(hashtable + MultinameHashtableOff::Size, size) ||
        !safe::Read(hashtable + MultinameHashtableOff::NumQuads, numQuads))
        return false;
    return IsReadablePointer(quadContainer) && numQuads > 0 &&
           numQuads <= 0x40000 && size <= numQuads;
}

bool GetGCListInfo(std::uintptr_t pool, std::uintptr_t listOffset,
                   std::uint32_t& count, std::uintptr_t& entries) {
    count = 0; entries = 0;
    const auto list = pool + listOffset;
    std::uintptr_t data = 0;
    if (!safe::Read(list + 0x00, data) || !safe::Read(list + 0x08, count))
        return false;
    if (count > 1'000'000) return false;
    if (!data) return count == 0;
    entries = data + 0x10;
    return IsReadablePointer(entries);
}

// ============================================================================
//  Scan state
// ============================================================================
struct ClassOffsetData {
    std::string qname;
    std::vector<std::uintptr_t> offsets;
};

struct ScanState {
    std::unordered_set<std::uintptr_t> seenTraits;
    std::unordered_set<std::uintptr_t> seenPools;
    std::vector<ClassOffsetData> classOffsets;
};

// ============================================================================
//  Class target filter — solo procesa clases relevantes para el bot
// ============================================================================
bool IsTargetQName(const std::string& q) {
    static const char* kTokens[] = {
        "Entity", "DisplayCache", "PhysObject",
        "GameManager", "Manager", "Hero", "Legend", "Weapon"
    };
    for (const char* t : kTokens) {
        if (q.find(t) != std::string::npos) return true;
    }
    return false;
}

// ============================================================================
//  Collect fields for one class, tracking runtime offsets
// ============================================================================
void CollectLiveMembers(std::uintptr_t traits, std::uintptr_t classTraits,
                        const std::string& qname, ScanState& state) {
    std::uintptr_t tb = 0;
    if (!ResolveCachedTraitsBindings(traits, tb) &&
        !(classTraits && classTraits != traits &&
          ResolveCachedTraitsBindings(classTraits, tb)))
        return;

    std::uintptr_t quadContainer = 0;
    std::uint32_t size = 0, numQuads = 0;
    if (!ReadBindingTableHeader(tb, quadContainer, size, numQuads)) return;

    ClassOffsetData classData;
    classData.qname = qname;

    const auto quads = quadContainer + MultinameHashtableOff::QuadArray;
    for (std::uint32_t i = 0; i < numQuads; ++i) {
        const auto e = quads +
            static_cast<std::uintptr_t>(i) * MultinameHashtableOff::QuadStride;
        std::uintptr_t nameObj = 0, bindingRaw = 0;
        if (!safe::Read(e + 0x00, nameObj) || !nameObj) continue;
        if (!safe::Read(e + 0x10, bindingRaw) || !bindingRaw) continue;
        std::string name;
        if (!ReadAvmString8(nameObj, name) || name.empty()) continue;

        const unsigned kind = static_cast<unsigned>(bindingRaw & 7);
        const auto id = static_cast<std::uint32_t>(bindingRaw >> 3);
        if (kind != 2 && kind != 3) continue;  // fields only

        const auto slotInfo = tb + TraitsBindingsOff::SlotInfo0 +
            static_cast<std::uintptr_t>(id) * TraitsBindingsOff::SlotStride;
        std::uint64_t offsetAndSst = 0;
        if (!safe::Read(slotInfo + 0x08, offsetAndSst)) continue;

        FieldInfo fi;
        fi.slotId = id;
        fi.sst = static_cast<std::uint32_t>(offsetAndSst & 0xF);
        fi.runtimeOffset = (offsetAndSst >> 4) * 4;
        fi.bind = bindingRaw;

        classData.offsets.push_back(fi.runtimeOffset);
        Cache::Instance().AddField(qname, name, fi);
    }

    if (!classData.offsets.empty()) {
        state.classOffsets.push_back(std::move(classData));
    }
}

// ============================================================================
//  Walk pools
// ============================================================================
void CollectPoolLive(std::uintptr_t core, std::uintptr_t pool, ScanState& state) {
    std::uintptr_t poolCore = 0;
    if (!safe::Read(pool + EngineOff::PoolCore, poolCore) || poolCore != core)
        return;

    std::uint32_t classCount = 0;
    std::uintptr_t classEntries = 0;
    if (!GetGCListInfo(pool, EngineOff::PoolClasses, classCount, classEntries))
        return;

    for (std::uint32_t i = 0; i < classCount; ++i) {
        std::uintptr_t classTraits = 0;
        if (!safe::Read(classEntries +
            static_cast<std::uintptr_t>(i) * sizeof(std::uintptr_t),
            classTraits) || !classTraits)
            continue;
        std::uintptr_t instanceTraits = 0;
        if (!safe::Read(classTraits + TraitsOff::ITraits, instanceTraits) ||
            !instanceTraits)
            continue;
        if (!state.seenTraits.insert(instanceTraits).second) continue;

        std::string qname;
        if (!ReadTraitsQualifiedName(instanceTraits, qname) || qname.empty())
            continue;
        if (!IsTargetQName(qname)) continue;

        Cache::Instance().AddClass(qname);
        CollectLiveMembers(instanceTraits, classTraits, qname, state);
    }
}

void WalkCore(std::uintptr_t core, ScanState& state) {
    std::uintptr_t node = 0;
    if (!safe::Read(core + EngineOff::CoreLivePools, node)) return;
    std::unordered_set<std::uintptr_t> seenNodes;
    while (node && seenNodes.insert(node).second) {
        if (seenNodes.size() > 100000) break;
        std::uintptr_t next = 0, weak = 0, pool = 0;
        if (!safe::Read(node + EngineOff::NodeNext, next)) break;
        if (safe::Read(node + EngineOff::NodeWeakPool, weak) && weak &&
            safe::Read(weak + EngineOff::WeakRefObject, pool) && pool &&
            state.seenPools.insert(pool).second) {
            CollectPoolLive(core, pool, state);
        }
        node = next;
    }
}

void DumpAllCores(std::uintptr_t heap, ScanState& state) {
    BasicListView collectors{};
    if (!safe::Read(heap + EngineOff::GCHeapCollectors, collectors)) return;
    if (collectors.count > collectors.capacity ||
        collectors.capacity > 0x10000 ||
        (!collectors.items && collectors.count))
        return;
    const std::uint32_t limit = collectors.holes
        ? collectors.capacity : collectors.count;
    std::unordered_set<std::uintptr_t> seenCores;
    for (std::uint32_t i = 0; i < limit; ++i) {
        std::uintptr_t gc = 0, core = 0;
        if (!safe::Read(collectors.items +
            static_cast<std::uintptr_t>(i) * sizeof(std::uintptr_t), gc) || !gc)
            continue;
        if (!safe::Read(gc + EngineOff::GCToAvmCore, core) || !core) continue;
        if (seenCores.insert(core).second) WalkCore(core, state);
    }
}

// ============================================================================
//  kCritical — offsets que el bot espera encontrar
//  Actualizado a los offsets de build 8771a971 / 27349014 (offsets.h)
// ============================================================================
struct CriticalSig {
    const char* name;
    std::uintptr_t value;
};

constexpr CriticalSig kCritical[] = {
    { "EntityFacingLeftEncoded", offsets::EntityFacingLeftEncoded },
    { "EntityDamage",            offsets::EntityDamage },
    { "EntityPositionStore",     offsets::EntityPositionStore },
    { "EntityPowerHandler",      offsets::EntityPowerHandler },
    { "EntityAirborneEncoded",   offsets::EntityAirborneEncoded },
    { "EntityStunnedEncoded",    offsets::EntityStunnedEncoded },
    { "EntityLegend",            offsets::EntityLegend },
    { "EntityTeamId",            offsets::EntityTeamId },
    { "EntityStateId",           offsets::EntityStateId },
};
constexpr int kCriticalCount =
    static_cast<int>(sizeof(kCritical) / sizeof(kCritical[0]));

std::string HexOf(std::uintptr_t v) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "0x%llX",
                  static_cast<unsigned long long>(v));
    return buf;
}

// ============================================================================
//  Verification: qué clase contiene más firmas críticas = "Entity"
// ============================================================================
Verification VerifyAgainstSchema(const ScanState& state) {
    Verification best;
    best.totalCritical = kCriticalCount;

    int bestMatch = 0;
    std::string bestQname;
    const ClassOffsetData* bestClass = nullptr;

    for (const auto& cls : state.classOffsets) {
        int match = 0;
        for (const auto& sig : kCritical) {
            for (const auto off : cls.offsets) {
                if (off == sig.value) { ++match; break; }
            }
        }
        if (match > bestMatch) {
            bestMatch = match;
            bestQname = cls.qname;
            bestClass = &cls;
        }
    }

    best.matchedCritical = bestMatch;
    best.entityClassQname = bestQname;

    for (const auto& sig : kCritical) {
        bool found = false;
        if (bestClass) {
            for (const auto off : bestClass->offsets) {
                if (off == sig.value) { found = true; break; }
            }
        }
        if (!found) {
            best.missingSignatures.push_back(
                std::string(sig.name) + " (" + HexOf(sig.value) + ")");
        }
    }
    return best;
}

// ============================================================================
//  Resolver public methods
// ============================================================================
Resolver& Resolver::Instance() {
    static Resolver r;
    return r;
}

void Resolver::RequestRefresh() {
    requested_.store(true, std::memory_order_release);
    std::lock_guard<std::mutex> lk(workerMutex_);
    if (!worker_.joinable()) {
        stop_.store(false, std::memory_order_release);
        worker_ = std::thread([this] { Worker(); });
    }
}

void Resolver::Worker() {
    while (!stop_.load(std::memory_order_acquire)) {
        if (!requested_.exchange(false, std::memory_order_acq_rel)) {
            Sleep(50);
            continue;
        }
        RefreshNow();
    }
}

void Resolver::RefreshNow() {
    if (busy_.exchange(true, std::memory_order_acq_rel)) return;
    const auto t0 = GetTickCount64();
    Cache::Instance().BeginScan();

    const auto air = reinterpret_cast<std::uintptr_t>(
        GetModuleHandleW(L"Adobe AIR.dll"));
    if (!air) {
        Cache::Instance().EndScan(Status::Failed,
            "Adobe AIR.dll not loaded", GetTickCount64() - t0);
        busy_.store(false);
        return;
    }

    const std::uintptr_t heapSlot = air + offsets::GCHeapSlotRva;
    std::uintptr_t heap = 0;
    if (!safe::Read(heapSlot, heap) || !heap) {
        Cache::Instance().EndScan(Status::Failed,
            "GCHeap slot unreadable (RVA 0x1218E08 stale?)",
            GetTickCount64() - t0);
        busy_.store(false);
        return;
    }

    ScanState state;
    DumpAllCores(heap, state);

    // Verify against kCritical
    Verification v = VerifyAgainstSchema(state);
    Cache::Instance().SetVerification(v);

    const auto snap = Cache::Instance().Snapshot();
    const std::uint64_t dur = GetTickCount64() - t0;

    if (snap.fieldsResolved == 0) {
        Cache::Instance().EndScan(Status::Failed,
            "no fields resolved: TraitsBindings empty or classes not active",
            dur);
    } else if (v.matchedCritical == 0) {
        Cache::Instance().EndScan(Status::Stale,
            "no critical offsets matched (offsets likely moved)",
            dur);
    } else if (v.matchedCritical * 100 < v.totalCritical * 80) {
        char buf[192];
        std::snprintf(buf, sizeof(buf),
            "partial match: %d/%d critical (offsets may have moved)",
            v.matchedCritical, v.totalCritical);
        Cache::Instance().EndScan(Status::Stale, buf, dur);
    } else if (v.matchedCritical == v.totalCritical) {
        Cache::Instance().EndScan(Status::Ready,
            "schema verified: all critical offsets present", dur);
    } else {
        char buf[192];
        std::snprintf(buf, sizeof(buf),
            "schema verified: %d/%d critical (minors may be stale)",
            v.matchedCritical, v.totalCritical);
        Cache::Instance().EndScan(Status::Ready, buf, dur);
    }

    busy_.store(false, std::memory_order_release);
}

void Resolver::Shutdown() {
    stop_.store(true, std::memory_order_release);
    requested_.store(true, std::memory_order_release);
    Join();
}

void Resolver::Join() {
    std::lock_guard<std::mutex> lk(workerMutex_);
    if (worker_.joinable()) worker_.join();
}

bool Resolver::Busy() const noexcept {
    return busy_.load(std::memory_order_acquire);
}

}  // namespace
}  // namespace xpe::internal::schema
