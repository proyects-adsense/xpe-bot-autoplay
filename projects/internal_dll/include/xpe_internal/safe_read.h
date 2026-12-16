#pragma once

#include <Windows.h>
#include <cstdint>
#include <cstring>

namespace xpe::internal::safe {

inline bool IsLikelyPointer(std::uintptr_t value) noexcept {
    return value >= 0x10000 && value <= 0x00007FFFFFFFFFFFULL;
}

inline std::uintptr_t UntagAtom(std::uintptr_t raw) noexcept {
    const std::uintptr_t untagged = raw & ~static_cast<std::uintptr_t>(7);
    if (IsLikelyPointer(untagged)) return untagged;
    if (IsLikelyPointer(raw)) return raw;
    return 0;
}

template <typename T>
bool Read(std::uintptr_t address, T& out) noexcept {
    out = T{};
    if (!address) return false;
#if defined(_MSC_VER)
    __try {
        std::memcpy(&out, reinterpret_cast<const void*>(address), sizeof(T));
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        out = T{};
        return false;
    }
#else
    std::memcpy(&out, reinterpret_cast<const void*>(address), sizeof(T));
    return true;
#endif
}

inline bool ReadPointer(std::uintptr_t address, std::uintptr_t& out) noexcept {
    std::uintptr_t raw = 0;
    if (!Read(address, raw)) {
        out = 0;
        return false;
    }
    out = UntagAtom(raw);
    return IsLikelyPointer(out);
}

}  // namespace xpe::internal::safe
