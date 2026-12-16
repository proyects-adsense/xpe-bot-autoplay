#include "xpe_loader/rpc.h"

#include <chrono>
#include <cstring>
#include <sstream>

namespace xpe::loader {
namespace {

constexpr std::uint32_t kHandshake = 0;
constexpr std::uint32_t kSetActivity = 1;

std::uint64_t UnixSeconds() {
    return static_cast<std::uint64_t>(
        std::chrono::duration_cast<std::chrono::seconds>(
            std::chrono::system_clock::now().time_since_epoch()).count());
}

}  // namespace

DiscordRpc::~DiscordRpc() {
    Stop();
}

bool DiscordRpc::Start(const std::string& clientId, DWORD targetPid) {
    Stop();
    if (clientId.empty() || targetPid == 0) return false;
    clientId_ = clientId;
    targetPid_ = targetPid;
    startedAt_ = UnixSeconds();
    if (!Connect()) return false;

    std::ostringstream handshake;
    handshake << "{\"v\":1,\"client_id\":\""
              << EscapeJson(clientId_) << "\"}";
    if (!Send(kHandshake, handshake.str())) {
        Stop();
        return false;
    }
    return Update("XPE Bot Loader", "Internal DLL loaded");
}

bool DiscordRpc::Connect() {
    for (int index = 0; index < 10; ++index) {
        std::wstring name = L"\\\\.\\pipe\\discord-ipc-" + std::to_wstring(index);
        pipe_ = CreateFileW(name.c_str(), GENERIC_READ | GENERIC_WRITE,
                            0, nullptr, OPEN_EXISTING, 0, nullptr);
        if (pipe_ != INVALID_HANDLE_VALUE) return true;
    }
    return false;
}

bool DiscordRpc::Send(std::uint32_t opcode, const std::string& payload) {
    if (!Connected() || payload.size() > 1024 * 1024) return false;
    const std::uint32_t length = static_cast<std::uint32_t>(payload.size());
    DWORD written = 0;
    if (!WriteFile(pipe_, &opcode, sizeof(opcode), &written, nullptr) ||
        written != sizeof(opcode)) return false;
    if (!WriteFile(pipe_, &length, sizeof(length), &written, nullptr) ||
        written != sizeof(length)) return false;
    if (length == 0) return true;
    return WriteFile(pipe_, payload.data(), length, &written, nullptr) != FALSE &&
           written == length;
}

std::string DiscordRpc::EscapeJson(const std::string& value) {
    std::string escaped;
    escaped.reserve(value.size());
    for (const char character : value) {
        switch (character) {
            case '\\': escaped += "\\\\"; break;
            case '"': escaped += "\\\""; break;
            case '\n': escaped += "\\n"; break;
            case '\r': escaped += "\\r"; break;
            case '\t': escaped += "\\t"; break;
            default: escaped += character; break;
        }
    }
    return escaped;
}

bool DiscordRpc::Update(const std::string& details, const std::string& state) {
    if (!Connected()) return false;
    std::ostringstream payload;
    payload << "{\"cmd\":\"SET_ACTIVITY\",\"args\":{\"pid\":"
            << targetPid_ << ",\"activity\":{\"details\":\""
            << EscapeJson(details) << "\",\"state\":\""
            << EscapeJson(state) << "\",\"timestamps\":{\"start\":"
            << startedAt_ << "}}},\"nonce\":\"xpe-loader\"}";
    if (!Send(kSetActivity, payload.str())) {
        Stop();
        return false;
    }
    return true;
}

void DiscordRpc::Stop() {
    if (Connected() && targetPid_ != 0) {
        std::ostringstream payload;
        payload << "{\"cmd\":\"SET_ACTIVITY\",\"args\":{\"pid\":"
                << targetPid_ << ",\"activity\":null},\"nonce\":\"xpe-clear\"}";
        Send(kSetActivity, payload.str());
    }
    if (pipe_ != INVALID_HANDLE_VALUE) {
        CloseHandle(pipe_);
        pipe_ = INVALID_HANDLE_VALUE;
    }
    clientId_.clear();
    targetPid_ = 0;
    startedAt_ = 0;
}

bool DiscordRpc::Connected() const noexcept {
    return pipe_ != INVALID_HANDLE_VALUE;
}

}  // namespace xpe::loader
