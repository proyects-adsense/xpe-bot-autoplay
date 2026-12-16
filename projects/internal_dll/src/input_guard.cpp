#include "xpe_internal/input_guard.h"

namespace xpe::internal {

bool InputGuard::CanSend(HWND gameWindow, bool botEnabled, bool haveYou,
                          bool haveEnemy, bool processSafe) const noexcept {
    if (!botEnabled || !haveYou || !haveEnemy || !processSafe || !gameWindow) return false;
    if (!IsWindow(gameWindow) || GetForegroundWindow() != gameWindow) return false;

    DWORD pid = 0;
    GetWindowThreadProcessId(gameWindow, &pid);
    DWORD selfPid = GetCurrentProcessId();
    return pid != 0 && pid == selfPid;
}

void InputGuard::SetAuthorized(bool authorized) noexcept {
    std::lock_guard lock(mutex_);
    authorized_ = authorized;
}

bool InputGuard::Authorized() const noexcept {
    std::lock_guard lock(mutex_);
    return authorized_;
}

void InputGuard::ReleaseAll() noexcept {
    std::vector<WORD> keys;
    {
        std::lock_guard lock(mutex_);
        authorized_ = false;
        keys.reserve(held_.size());
        for (const WORD key : held_) keys.push_back(key);
        held_.clear();
    }

    // Release only keys that this guard actually pressed. Sending blanket
    // key-up events could interfere with the user's physical input.
    for (const WORD key : keys) {
        INPUT input{};
        input.type = INPUT_KEYBOARD;
        input.ki.wVk = key;
        input.ki.dwFlags = KEYEVENTF_KEYUP;
        SendInput(1, &input, sizeof(input));
    }
}

bool InputGuard::Tap(HWND gameWindow, WORD key, UINT holdMs) noexcept {
    // Authorization is refreshed by the runtime loop, while this second
    // foreground/PID check closes the gap between refreshes and the key-down.
    if (!gameWindow || !IsWindow(gameWindow) ||
        GetForegroundWindow() != gameWindow) return false;
    DWORD pid = 0;
    GetWindowThreadProcessId(gameWindow, &pid);
    const DWORD selfPid = GetCurrentProcessId();
    if (pid == 0 || pid != selfPid) return false;
    {
        std::lock_guard lock(mutex_);
        if (!authorized_ || held_.contains(key)) return false;
        held_.insert(key);
    }

    INPUT input{};
    input.type = INPUT_KEYBOARD;
    input.ki.wVk = key;
    if (SendInput(1, &input, sizeof(input)) != 1) {
        std::lock_guard lock(mutex_);
        held_.erase(key);
        return false;
    }

    Sleep(holdMs);

    input.ki.dwFlags = KEYEVENTF_KEYUP;
    const bool released = SendInput(1, &input, sizeof(input)) == 1;
    {
        std::lock_guard lock(mutex_);
        held_.erase(key);
    }
    return released;
}

}  // namespace xpe::internal
