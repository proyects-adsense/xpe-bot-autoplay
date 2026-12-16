#pragma once

#include <cstdint>
#include <mutex>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace xpe::internal::schema {

enum class Status {
    NotRun,
    Scanning,
    Ready,
    Stale,
    Failed,
    Partial
};

struct FieldInfo {
    std::uintptr_t runtimeOffset = 0;
    std::uint32_t slotId = 0;
    std::uint32_t sst = 0;
    std::uint64_t bind = 0;
};

struct Verification {
    int matchedCritical = 0;
    int totalCritical = 0;
    std::vector<std::string> missingSignatures;  // "EntityFacing (0x118)"
    std::string entityClassQname;                // detección por firma
};

struct UiSnapshot {
    Status status = Status::NotRun;
    std::string message;
    std::size_t classesResolved = 0;
    std::size_t fieldsResolved = 0;
    std::uint64_t lastRefreshMs = 0;
    std::uint64_t refreshDurationMs = 0;
    Verification verification;
};

class Cache final {
public:
    static Cache& Instance();

    void BeginScan();
    void EndScan(Status status, const std::string& message, std::uint64_t durationMs);
    void AddClass(const std::string& qname);
    void AddField(const std::string& qname, const std::string& field, const FieldInfo& info);
    void SetVerification(Verification v);

    std::optional<FieldInfo> Find(const std::string& qname, const std::string& field) const;
    bool HasClass(const std::string& qname) const;
    UiSnapshot Snapshot() const;
    void MarkStale(const std::string& detail);

private:
    mutable std::mutex mutex_;
    Status status_ = Status::NotRun;
    std::string message_;
    std::unordered_map<std::string, std::unordered_map<std::string, FieldInfo>> classes_;
    std::size_t fieldCount_ = 0;
    std::uint64_t lastRefreshMs_ = 0;
    std::uint64_t durationMs_ = 0;
    Verification verification_;
};

}  // namespace xpe::internal::schema
