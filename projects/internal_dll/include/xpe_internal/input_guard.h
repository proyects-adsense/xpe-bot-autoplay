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

    // Single key: keydown, wait holdMs, keyup. For neutral actions.
    bool Tap(HWND gameWindow, WORD key, UINT holdMs = 15) noexcept;

    // Sustained hold: keydown only, tracked in held_. Release with Release().
    // Used for directional pressure (Approach, Retreat).
    bool Hold(HWND gameWindow, WORD key) noexcept;
    bool Release(HWND gameWindow, WORD key) noexcept;

    // Atomic directional input: hold direction → tap action → release direction.
    // If action == 0, just holds direction for holdMs then releases.
    // If direction == 0, behaves like Tap(action, holdMs).
    bool Chord(HWND gameWindow, WORD direction, WORD action,
               UINT holdMs = 25) noexcept;

private:
    mutable std::mutex mutex_;
    bool authorized_ = false;
    std::unordered_set<WORD> held_;
};

}  // namespace xpe::internal
