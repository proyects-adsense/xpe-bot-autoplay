#include "xpe_internal/schema_cache.h"

#include <Windows.h>

namespace xpe::internal::schema {

Cache& Cache::Instance() {
    static Cache c;
    return c;
}

void Cache::BeginScan() {
    std::lock_guard lock(mutex_);
    status_ = Status::Scanning;
    message_ = "scanning...";
    classes_.clear();
    fieldCount_ = 0;
    verification_ = {};
}

void Cache::EndScan(Status status, const std::string& message, std::uint64_t durationMs) {
    std::lock_guard lock(mutex_);
    status_ = status;
    message_ = message;
    durationMs_ = durationMs;
    lastRefreshMs_ = static_cast<std::uint64_t>(GetTickCount64());
}

void Cache::AddClass(const std::string& qname) {
    std::lock_guard lock(mutex_);
    classes_.emplace(qname, std::unordered_map<std::string, FieldInfo>{});
}

void Cache::AddField(const std::string& qname, const std::string& field, const FieldInfo& info) {
    std::lock_guard lock(mutex_);
    auto& m = classes_[qname];
    if (m.emplace(field, info).second) {
        ++fieldCount_;
    }
}

void Cache::SetVerification(Verification v) {
    std::lock_guard lock(mutex_);
    verification_ = std::move(v);
}

std::optional<FieldInfo> Cache::Find(const std::string& qname, const std::string& field) const {
    std::lock_guard lock(mutex_);
    auto ci = classes_.find(qname);
    if (ci == classes_.end()) return std::nullopt;
    auto fi = ci->second.find(field);
    if (fi == ci->second.end()) return std::nullopt;
    return fi->second;
}

bool Cache::HasClass(const std::string& qname) const {
    std::lock_guard lock(mutex_);
    return classes_.find(qname) != classes_.end();
}

UiSnapshot Cache::Snapshot() const {
    std::lock_guard lock(mutex_);
    UiSnapshot s;
    s.status = status_;
    s.message = message_;
    s.classesResolved = classes_.size();
    s.fieldsResolved = fieldCount_;
    s.lastRefreshMs = lastRefreshMs_;
    s.refreshDurationMs = durationMs_;
    s.verification = verification_;
    return s;
}

void Cache::MarkStale(const std::string& detail) {
    std::lock_guard lock(mutex_);
    status_ = Status::Stale;
    message_ = detail;
}

}  // namespace xpe::internal::schema
