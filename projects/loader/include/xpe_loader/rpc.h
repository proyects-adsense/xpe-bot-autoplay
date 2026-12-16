#pragma once

#include <Windows.h>

#include <cstdint>
#include <string>

namespace xpe::loader {

// Optional Discord Rich Presence owned by the external loader. The internal
// DLL has no Discord/IPC dependency and remains focused on in-process state.
class DiscordRpc final {
public:
    DiscordRpc() = default;
    ~DiscordRpc();
    DiscordRpc(const DiscordRpc&) = delete;
    DiscordRpc& operator=(const DiscordRpc&) = delete;

    bool Start(const std::string& clientId, DWORD targetPid);
    bool Update(const std::string& details, const std::string& state);
    void Stop();
    bool Connected() const noexcept;

private:
    bool Connect();
    bool Send(std::uint32_t opcode, const std::string& payload);
    static std::string EscapeJson(const std::string& value);

    HANDLE pipe_ = INVALID_HANDLE_VALUE;
    std::string clientId_;
    DWORD targetPid_ = 0;
    std::uint64_t startedAt_ = 0;
};

}  // namespace xpe::loader
