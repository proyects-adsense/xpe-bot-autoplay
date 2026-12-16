#pragma once

#include <Windows.h>
#include <mutex>
#include <unordered_set>
#include <vector>

namespace xpe::internal {

class InputGuard final {
public:
    bool CanSend(HWND gameWindow, bool botEnabled, bool haveYou,
                 bool haveEnemy, bool processSafe) const noexcept;
    void SetAuthorized(bool authorized) noexcept;
    bool Authorized() const noexcept;
    void ReleaseAll() noexcept;
    bool Tap(HWND gameWindow, WORD key, UINT holdMs = 15) noexcept;

private:
    mutable std::mutex mutex_;
    bool authorized_ = false;
    std::unordered_set<WORD> held_;
};

}  // namespace xpe::internal
