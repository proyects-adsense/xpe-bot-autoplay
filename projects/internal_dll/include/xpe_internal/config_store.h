#pragma once

#include "ui_model.h"

#include <array>
#include <cstddef>
#include <functional>
#include <mutex>

namespace xpe::internal {

class ConfigStore final {
public:
    static constexpr std::size_t SlotCount = 3;

    UiConfig Snapshot() const;
    void Apply(const std::function<void(UiConfig&)>& mutator);
    void DisableAutomation();

    bool SaveSlot(std::size_t slot);
    bool LoadSlot(std::size_t slot);
    void ResetCurrent();
    bool SlotUsed(std::size_t slot) const;
    void LoadFromDisk();

private:
    bool SaveDiskLocked() const;
    bool LoadDiskLocked();

    mutable std::mutex mutex_;
    UiConfig current_{};
    std::array<UiConfig, SlotCount> slots_{};
    std::array<bool, SlotCount> used_{};
};

}  // namespace xpe::internal
