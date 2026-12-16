#include "xpe_internal/input_guard.h"

namespace xpe::internal {
namespace {

// Single source of truth for the focus/PID check. Used by Tap, Hold and Chord
// through Hold/Tap. Returns true only when the game window is foreground AND
// belongs to our own process (injected DLL).
bool PassesForegroundCheck(HWND gameWindow) noexcept {
    if (!gameWindow || !IsWindow(gameWindow)) return false;
    if (GetForegroundWindow() != gameWindow) return false;
    DWORD pid = 0;
    GetWindowThreadProcessId(gameWindow, &pid);
    return pid != 0 && pid == GetCurrentProcessId();
}

}  // namespace

bool InputGuard::CanSend(HWND gameWindow, bool botEnabled, bool haveYou,
                          bool haveEnemy, bool processSafe) const noexcept {
    if (!botEnabled || !haveYou || !haveEnemy || !processSafe || !gameWindow) {
        return false;
    }
    return PassesForegroundCheck(gameWindow);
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
    if (key == 0) return false;
    if (!PassesForegroundCheck(gameWindow)) return false;

    // Reserve the key in held_ atomically. Prevents overlapping taps of the
    // same key (would double-fire the keydown) and prevents Tap while the
    // same key is held by Hold().
    {
        std::lock_guard lock(mutex_);
        if (!authorized_) return false;
        if (held_.contains(key)) return false;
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

    if (holdMs > 0) Sleep(holdMs);

    input.ki.dwFlags = KEYEVENTF_KEYUP;
    const bool released = SendInput(1, &input, sizeof(input)) == 1;
    {
        std::lock_guard lock(mutex_);
        held_.erase(key);
    }
    return released;
}

bool InputGuard::Hold(HWND gameWindow, WORD key) noexcept {
    if (key == 0) return false;
    if (!PassesForegroundCheck(gameWindow)) return false;

    {
        std::lock_guard lock(mutex_);
        if (!authorized_) return false;
        // Already held — idempotent, still return true
        if (held_.contains(key)) return true;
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
    return true;
}

bool InputGuard::Release(HWND gameWindow, WORD key) noexcept {
    // Release is always safe — no focus check, no auth check. The key was
    // inserted into held_ by Hold/Tap/Chord earlier, so it belongs to us.
    // If it's not in held_, the user is pressing it physically → do nothing.
    (void)gameWindow;
    if (key == 0) return true;

    bool wasHeld = false;
    {
        std::lock_guard lock(mutex_);
        wasHeld = held_.erase(key) > 0;
    }
    if (!wasHeld) return true;

    INPUT input{};
    input.type = INPUT_KEYBOARD;
    input.ki.wVk = key;
    input.ki.dwFlags = KEYEVENTF_KEYUP;
    SendInput(1, &input, sizeof(input));
    return true;
}

bool InputGuard::Chord(HWND gameWindow, WORD direction, WORD action,
                        UINT holdMs) noexcept {
    // Case 1: direction only — hold for holdMs then release (used for
    // Approach/Retreat when caller doesn't want sustained hold).
    if (direction != 0 && action == 0) {
        if (!Hold(gameWindow, direction)) return false;
        if (holdMs > 0) Sleep(holdMs);
        Release(gameWindow, direction);
        return true;
    }

    // Case 2: action only — degrade to Tap.
    if (direction == 0) {
        return Tap(gameWindow, action, holdMs);
    }

    // Case 3: both — hold direction, tap action, release direction.
    // SendInput preserves order across calls, so direction is guaranteed to
    // be pressed before action and released after.
    if (!Hold(gameWindow, direction)) return false;
    const bool tapped = Tap(gameWindow, action, holdMs);
    Release(gameWindow, direction);
    return tapped;
}

}  // namespace xpe::internal
