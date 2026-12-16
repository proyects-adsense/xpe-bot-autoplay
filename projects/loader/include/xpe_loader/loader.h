#pragma once

#include <Windows.h>
#include <string>

namespace xpe::loader {

enum class SessionState {
    Idle,
    TargetFound,
    Validated,
    Injecting,
    Loaded,
    Unloading,
    Stopped,
    Error,
};

struct Target {
    DWORD pid = 0;
    HWND window = nullptr;
    std::wstring imageName;
};

class LoaderSession final {
public:
    LoaderSession() = default;
    ~LoaderSession();
    LoaderSession(const LoaderSession&) = delete;
    LoaderSession& operator=(const LoaderSession&) = delete;

    bool FindTarget(const std::wstring& imageName);
    bool ValidateTarget();
    bool LoadInternalModule(const std::wstring& dllPath);
    bool RequestSafeUnload();
    bool TargetAlive() const;

    const Target& target() const noexcept { return target_; }
    SessionState state() const noexcept { return state_; }
    const std::wstring& error() const noexcept { return error_; }

private:
    HWND FindMainWindow(DWORD pid) const;
    bool IsCompatibleTarget() const;
    bool SetError(const wchar_t* message);

    Target target_{};
    HANDLE process_ = nullptr;
    SessionState state_ = SessionState::Idle;
    std::wstring error_;
};

}  // namespace xpe::loader
