#pragma once

#include "actor.h"
#include "ui_model.h"

#include <mutex>
#include <string>

namespace xpe::internal {

class Diagnostics final {
public:
    void Start();
    void Stop();
    void Write(const RuntimeSnapshot& snapshot, const DecisionState& decision,
               bool force = false);

private:
    std::mutex mutex_;
    std::string path_;
    std::uint64_t lastWriteMs_ = 0;
};

}  // namespace xpe::internal
