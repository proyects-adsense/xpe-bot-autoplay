#include "xpe_internal/schema_resolver.h"
#include "xpe_internal/schema_cache.h"
#include "xpe_internal/safe_read.h"

#include <Windows.h>
#include <cstring>
#include <string>
#include <unordered_set>
#include <vector>

namespace xpe::internal::schema {
namespace {

// --- offsets del runtime AIR (tomados del dumper, no del ABC) ---
namespace EngineOff {
    constexpr std::uintptr_t GCHeapSlotRva = 0x1218E08;
    constexpr std::uintptr_t GCHeapCollectors = 0xA688;
    constexpr std::uintptr_t GCToAvmCore = 0x870;
    constexpr std::uintptr_t CoreLivePools = 0x78;
    constexpr std::uintptr_t NodeNext = 0x38;
    constexpr std::uintptr_t NodeWeakPool = 0x40;
    constexpr std::uintptr_t WeakRefObject = 0x00;
    constexpr std::uintptr_t PoolCore = 0x08;
    constexpr std::uintptr_t PoolClasses = 0x140;
}

namespace AvmStringOff {
    constexpr std::uintptr_t DependentOffset = 0x08;
    constexpr std::uintptr_t Data = 0x10;
    constexpr std::uintptr_t Master = 0x18;
    constexpr std::uintptr_t Metadata = 0x20;
}

namespace TraitsOff {
    constexpr std::uintptr_t ITraits = 0x80;
    constexpr std::uintptr_t Namespace = 0x88;
    constexpr std::uintptr_t Name = 0x90;
}

namespace NamespaceOff {
    constexpr std::uintptr_t UriAndType = 0x18;
    constexpr std::uintptr_t TypeMask = 0x7;
}

namespace TraitsBindingsOff {
    constexpr std::uintptr_t Owner = 0x10;
    constexpr std::uintptr_t Bindings = 0x20;
    constexpr std::uintptr_t SlotCount = 0x28;
    constexpr std::uintptr_t MethodCount = 0x2C;
    constexpr std::uintptr_t SlotInfo0 = 0x38;
    constexpr std::uintptr_t SlotStride = 0x10;
}

namespace MultinameHashtableOff {
    constexpr std::uintptr_t Quads = 0x08;
    constexpr std::uintptr_t Size = 0x10;
    constexpr std::uintptr_t NumQuads = 0x14;
    constexpr std::uintptr_t QuadArray = 0x10;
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

// --- adaptación de safe read del dumper ---
bool ReadBytes(std::uintptr_t addr, void* out, std::size_t len) {
    if (!addr || !out || !len) return false;
    __try {
        std::memcpy(out, reinterpret_cast<const void*>(addr), len);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool IsReadablePointer(std::uintptr_t address, std::size_t bytes = 1) {
    if (!safe::IsLikelyPointer(address) || bytes == 0) return false;
    MEMORY_BASIC_INFORMATION mbi{};
    if (!VirtualQuery(reinterpret_cast<LPCVOID>(address), &mbi, sizeof(mbi)))
        return false;
    if (mbi.State != MEM_COMMIT || (mbi.Protect & PAGE_GUARD) ||
        (mbi.Protect & PAGE_NOACCESS))
        return false;
    const auto base = reinterpret_cast<std::uintptr_t>(mbi.BaseAddress);
    const auto end = base + mbi.RegionSize;
    if (end < base || address > end) return false;
    return bytes <= end - address;
}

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
    if (!safe::Read(stringObject + AvmStringOff::Metadata, metadata))
        return false;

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

// --- filtro ligero de clases objetivo ---
bool IsTargetQName(const std::string& q) {
    static const char* kTokens[] = {
        "Entity", "DisplayCache", "PhysObject", "GameManager",
        "Manager", "Hero", "Legend", "Weapon"
    };
    for (const char* t : kTokens)
        if (q.find(t) != std::string::npos) return true;
    return false;
}

// --- resto de helpers del dumper, sin cambios de fondo ---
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
    if (ValidateTraitsBindings(cache, traits)) {
        tb = cache;
        return true;
    }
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

void CollectLiveMembers(std::uintptr_t traits, std::uintptr_t classTraits,
                        const std::string& qname) {
    std::uintptr_t tb = 0;
    if (!ResolveCachedTraitsBindings(traits, tb) &&
        !(classTraits && classTraits != traits &&
          ResolveCachedTraitsBindings(classTraits, tb)))
        return;

    std::uintptr_t quadContainer = 0;
    std::uint32_t size = 0, numQuads = 0;
    if (!ReadBindingTableHeader(tb, quadContainer, size, numQuads)) return;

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
        if (kind != 2 && kind != 3) continue;  // solo fields

        const auto slotInfo = tb + TraitsBindingsOff::SlotInfo0 +
            static_cast<std::uintptr_t>(id) * TraitsBindingsOff::SlotStride;
        std::uint64_t offsetAndSst = 0;
        if (!safe::Read(slotInfo + 0x08, offsetAndSst)) continue;

        FieldInfo fi;
        fi.slotId = id;
        fi.sst = static_cast<std::uint32_t>(offsetAndSst & 0xF);
        fi.runtimeOffset = (offsetAndSst >> 4) * 4;
        fi.bind = bindingRaw;
        Cache::Instance().AddField(qname, name, fi);
    }
}

void CollectPoolLive(std::uintptr_t core, std::uintptr_t pool,
                     std::unordered_set<std::uintptr_t>& seenTraits) {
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
        if (!seenTraits.insert(instanceTraits).second) continue;

        std::string qname;
        if (!ReadTraitsQualifiedName(instanceTraits, qname) || qname.empty())
            continue;
        if (!IsTargetQName(qname)) continue;

        Cache::Instance().AddClass(qname);
        CollectLiveMembers(instanceTraits, classTraits, qname);
    }
}

void WalkCore(std::uintptr_t core,
              std::unordered_set<std::uintptr_t>& seenPools,
              std::unordered_set<std::uintptr_t>& seenTraits) {
    std::uintptr_t node = 0;
    if (!safe::Read(core + EngineOff::CoreLivePools, node)) return;

    std::unordered_set<std::uintptr_t> seenNodes;
    while (node && seenNodes.insert(node).second) {
        if (seenNodes.size() > 100000) break;
        std::uintptr_t next = 0, weak = 0, pool = 0;
        if (!safe::Read(node + EngineOff::NodeNext, next)) break;
        if (safe::Read(node + EngineOff::NodeWeakPool, weak) && weak &&
            safe::Read(weak + EngineOff::WeakRefObject, pool) && pool &&
            seenPools.insert(pool).second) {
            CollectPoolLive(core, pool, seenTraits);
        }
        node = next;
    }
}

void DumpAllCores(std::uintptr_t heap,
                  std::unordered_set<std::uintptr_t>& seenPools,
                  std::unordered_set<std::uintptr_t>& seenTraits) {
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
        if (seenCores.insert(core).second)
            WalkCore(core, seenPools, seenTraits);
    }
}

std::uintptr_t FindAirBase() {
    return reinterpret_cast<std::uintptr_t>(
        GetModuleHandleW(L"Adobe AIR.dll"));
}

}  // namespace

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

    const std::uintptr_t air = FindAirBase();
    if (!air) {
        Cache::Instance().EndScan(Status::Failed,
            "Adobe AIR.dll no cargado", GetTickCount64() - t0);
        busy_.store(false);
        return;
    }

    const std::uintptr_t heapSlot = air + EngineOff::GCHeapSlotRva;
    std::uintptr_t heap = 0;
    if (!safe::Read(heapSlot, heap) || !heap) {
        Cache::Instance().EndScan(Status::Failed,
            "GCHeap slot no legible (RVA 0x1218E08 desactualizado?)",
            GetTickCount64() - t0);
        busy_.store(false);
        return;
    }

    std::unordered_set<std::uintptr_t> seenPools;
    std::unordered_set<std::uintptr_t> seenTraits;
    DumpAllCores(heap, seenPools, seenTraits);

    const auto snap = Cache::Instance().Snapshot();
    if (snap.fieldsResolved == 0) {
        Cache::Instance().EndScan(Status::Failed,
            "Ningun campo resuelto: TraitsBindings vacio o clases objetivo ausentes",
            GetTickCount64() - t0);
    } else {
        Cache::Instance().EndScan(Status::Ready,
            "Schema resuelto", GetTickCount64() - t0);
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

}  // namespace xpe::internal::schema
