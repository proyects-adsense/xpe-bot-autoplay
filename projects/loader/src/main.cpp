#include "xpe_loader/loader.h"
#include "xpe_loader/loader_panel.h"
#include "xpe_loader/rpc.h"

#include <TlHelp32.h>
#include <shellapi.h>

#include <algorithm>
#include <cwctype>
#include <filesystem>
#include <string>

namespace xpe::loader {
namespace {

std::wstring Lower(std::wstring value) {
    std::transform(value.begin(), value.end(), value.begin(), [](wchar_t c) {
        return static_cast<wchar_t>(towlower(c));
    });
    return value;
}

}  // namespace

LoaderSession::~LoaderSession() {
    if (process_) {
        CloseHandle(process_);
        process_ = nullptr;
    }
}

bool LoaderSession::SetError(const wchar_t* message) {
    error_ = message ? message : L"unknown loader error";
    state_ = SessionState::Error;
    return false;
}

HWND LoaderSession::FindMainWindow(DWORD pid) const {
    struct Context {
        DWORD pid;
        HWND result;
    } context{ pid, nullptr };

    EnumWindows([](HWND window, LPARAM parameter) -> BOOL {
        auto* context = reinterpret_cast<Context*>(parameter);
        DWORD windowPid = 0;
        GetWindowThreadProcessId(window, &windowPid);
        if (windowPid == context->pid && IsWindowVisible(window) &&
            GetWindow(window, GW_OWNER) == nullptr) {
            context->result = window;
            return FALSE;
        }
        return TRUE;
    }, reinterpret_cast<LPARAM>(&context));
    return context.result;
}

bool LoaderSession::FindTarget(const std::wstring& imageName) {
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE) return SetError(L"CreateToolhelp32Snapshot failed");

    PROCESSENTRY32W entry{};
    entry.dwSize = sizeof(entry);
    const std::wstring wanted = Lower(imageName);
    bool found = false;
    if (Process32FirstW(snapshot, &entry)) {
        do {
            if (Lower(entry.szExeFile) == wanted) {
                HWND window = FindMainWindow(entry.th32ProcessID);
                if (!window) continue;
                target_.pid = entry.th32ProcessID;
                target_.imageName = entry.szExeFile;
                target_.window = window;
                found = true;
                break;
            }
        } while (Process32NextW(snapshot, &entry));
    }
    CloseHandle(snapshot);

    if (!found) return SetError(L"target process or top-level window not found");
    state_ = SessionState::TargetFound;
    return true;
}

bool LoaderSession::IsCompatibleTarget() const {
    if (!process_) return false;
    BOOL wow64 = FALSE;
    if (!IsWow64Process(process_, &wow64)) return false;
#if defined(_WIN64)
    return wow64 == FALSE;
#else
    return wow64 == TRUE;
#endif
}

bool LoaderSession::ValidateTarget() {
    if (state_ != SessionState::TargetFound) return SetError(L"target must be found before validation");
    process_ = OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ |
                           PROCESS_VM_WRITE | PROCESS_VM_OPERATION | PROCESS_CREATE_THREAD,
                           FALSE, target_.pid);
    if (!process_) return SetError(L"OpenProcess failed; run the loader elevated");

    DWORD exitCode = 0;
    if (!GetExitCodeProcess(process_, &exitCode) || exitCode != STILL_ACTIVE) {
        return SetError(L"target process is not running");
    }
    DWORD windowPid = 0;
    GetWindowThreadProcessId(target_.window, &windowPid);
    if (!IsWindow(target_.window) || windowPid != target_.pid) {
        return SetError(L"target window no longer belongs to the target process");
    }
    if (!IsCompatibleTarget()) return SetError(L"target architecture is incompatible with this loader");

    state_ = SessionState::Validated;
    return true;
}

bool LoaderSession::LoadInternalModule(const std::wstring& dllPath) {
    if (state_ != SessionState::Validated) return SetError(L"target must be validated before loading");
    if (dllPath.empty() || !std::filesystem::exists(dllPath)) return SetError(L"internal DLL path does not exist");

    DWORD exitCode = 0;
    if (!GetExitCodeProcess(process_, &exitCode) || exitCode != STILL_ACTIVE) {
        return SetError(L"target process stopped before injection");
    }
    DWORD windowPid = 0;
    GetWindowThreadProcessId(target_.window, &windowPid);
    if (!IsWindow(target_.window) || windowPid != target_.pid) {
        return SetError(L"target window changed before injection");
    }

    const std::filesystem::path absolutePath = std::filesystem::absolute(dllPath);
    if (!std::filesystem::exists(absolutePath)) return SetError(L"internal DLL path does not exist");

    state_ = SessionState::Injecting;
    const std::wstring pathString = absolutePath.wstring();
    const SIZE_T bytes = (pathString.size() + 1) * sizeof(wchar_t);
    void* remotePath = VirtualAllocEx(process_, nullptr, bytes, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!remotePath) return SetError(L"VirtualAllocEx failed");

    SIZE_T written = 0;
    bool ok = WriteProcessMemory(process_, remotePath, pathString.c_str(), bytes, &written) != FALSE && written == bytes;
    if (!ok) {
        VirtualFreeEx(process_, remotePath, 0, MEM_RELEASE);
        return SetError(L"WriteProcessMemory failed");
    }

    HMODULE kernel32 = GetModuleHandleW(L"kernel32.dll");
    auto loadLibrary = kernel32 ? GetProcAddress(kernel32, "LoadLibraryW") : nullptr;
    if (!loadLibrary) {
        VirtualFreeEx(process_, remotePath, 0, MEM_RELEASE);
        return SetError(L"LoadLibraryW could not be resolved");
    }

    HANDLE thread = CreateRemoteThread(process_, nullptr, 0,
        reinterpret_cast<LPTHREAD_START_ROUTINE>(loadLibrary), remotePath, 0, nullptr);
    if (!thread) {
        VirtualFreeEx(process_, remotePath, 0, MEM_RELEASE);
        return SetError(L"CreateRemoteThread failed");
    }

    DWORD waitResult = WaitForSingleObject(thread, 15000);
    if (waitResult == WAIT_TIMEOUT) {
        // Do not free remotePath while LoadLibraryW may still be reading it.
        waitResult = WaitForSingleObject(thread, INFINITE);
    }
    DWORD remoteLoadResult = 0;
    ok = waitResult == WAIT_OBJECT_0 &&
         GetExitCodeThread(thread, &remoteLoadResult) != FALSE &&
         remoteLoadResult != 0;
    CloseHandle(thread);
    VirtualFreeEx(process_, remotePath, 0, MEM_RELEASE);
    if (!ok) return SetError(L"the internal DLL did not report a loaded module");

    // GetExitCodeThread is only a DWORD and cannot safely carry a 64-bit
    // HMODULE. The loader intentionally does not retain a truncated address;
    // safe unload is a separate export-resolution maintenance task.
    state_ = SessionState::Loaded;
    return true;
}

bool LoaderSession::RequestSafeUnload() {
    // Deliberately not implemented as a raw FreeLibrary remote thread. The
    // internal DLL owns its worker thread and must receive XpeRequestUnload;
    // the export-RVA protocol is kept in this project for the maintenance pass.
    if (state_ != SessionState::Loaded) return SetError(L"no loaded internal module to unload");
    return SetError(L"safe unload export protocol is reserved for the loader maintenance pass");
}

bool LoaderSession::TargetAlive() const {
    if (!process_) return false;
    DWORD exitCode = 0;
    return GetExitCodeProcess(process_, &exitCode) != FALSE &&
           exitCode == STILL_ACTIVE && IsWindow(target_.window);
}

}  // namespace xpe::loader

namespace {

xpe::loader::LoaderPanelState PanelStateFor(
    const xpe::loader::LoaderSession& session,
    const std::filesystem::path& dllPath,
    bool rpcConnected,
    const std::wstring& status,
    const std::wstring& detail) {
    using namespace xpe::loader;
    LoaderPanelState state;
    state.targetName = session.target().imageName.empty()
        ? L"Brawlhalla.exe" : session.target().imageName;
    state.pid = session.target().pid == 0
        ? L"—" : std::to_wstring(session.target().pid);
    state.dllPath = dllPath.empty() ? L"—" : dllPath.wstring();
    state.status = status;
    state.detail = detail;
    state.targetFound = session.state() == SessionState::TargetFound ||
                        session.state() == SessionState::Validated ||
                        session.state() == SessionState::Injecting ||
                        session.state() == SessionState::Loaded ||
                        session.state() == SessionState::Unloading ||
                        session.state() == SessionState::Stopped;
    state.validated = session.state() == SessionState::Validated ||
                      session.state() == SessionState::Injecting ||
                      session.state() == SessionState::Loaded ||
                      session.state() == SessionState::Unloading ||
                      session.state() == SessionState::Stopped;
    state.loaded = session.state() == SessionState::Loaded;
    state.targetAlive = session.TargetAlive();
    state.rpcConnected = rpcConnected;
    return state;
}

void RunLoaderPanel(xpe::loader::LoaderPanel& panel,
                    xpe::loader::LoaderPanelState state,
                    xpe::loader::LoaderSession& session,
                    xpe::loader::DiscordRpc& rpc) {
    panel.SetState(state);
    DWORD lastRpcUpdate = 0;
    while (panel.Pump()) {
        const DWORD now = GetTickCount();
        if (rpc.Connected() && (now - lastRpcUpdate >= 1000)) {
            rpc.Update("XPE Bot Loader", "Internal DLL active");
            lastRpcUpdate = now;
        }
        state.targetAlive = session.TargetAlive();
        state.rpcConnected = rpc.Connected();
        if (state.loaded && !state.targetAlive) {
            state.status = L"target process exited";
            state.detail = L"the operating system owns final process cleanup";
        }
        panel.SetState(state);
        Sleep(16);
    }
    panel.Destroy();
}

}  // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int) {
    using namespace xpe::loader;
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    std::filesystem::path dllPath;
    // The polished loader UI is the default. --once keeps the original
    // terminal-friendly one-shot behavior for scripts and CI smoke tests.
    bool stayResident = true;
    for (int index = 1; argv && index < argc; ++index) {
        if (std::wstring(argv[index]) == L"--stay") {
            stayResident = true;
        } else if (std::wstring(argv[index]) == L"--once") {
            stayResident = false;
        } else if (dllPath.empty()) {
            dllPath = argv[index];
        }
    }
    if (dllPath.empty() && argc > 0 && argv) {
        dllPath = std::filesystem::path(argv[0]).parent_path() / L"xpe_internal.dll";
    }

    LoaderSession session;
    const bool loaded = session.FindTarget(L"Brawlhalla.exe") &&
                        session.ValidateTarget() &&
                        session.LoadInternalModule(dllPath.wstring());

    DiscordRpc rpc;
    char clientId[128]{};
    const DWORD clientIdLength = GetEnvironmentVariableA(
        "XPE_DISCORD_CLIENT_ID", clientId, static_cast<DWORD>(sizeof(clientId)));
    if (loaded && clientIdLength != 0 && clientIdLength < sizeof(clientId) &&
        rpc.Start(clientId, session.target().pid)) {
        stayResident = true;
    }

    const std::wstring error = session.error().empty()
        ? L"loader failed before validation" : session.error();
    LoaderPanel panel;
    if (stayResident && panel.Create(instance)) {
        const std::wstring status = loaded
            ? L"internal DLL loaded successfully" : error;
        const std::wstring detail = loaded
            ? L"the internal panel owns runtime state; this window remains external"
            : L"no injection or input path is authorized after a failed check";
        const LoaderPanelState state = PanelStateFor(
            session, dllPath, rpc.Connected(), status, detail);
        RunLoaderPanel(panel, state, session, rpc);
    } else if (!loaded) {
        MessageBoxW(nullptr, error.c_str(), L"XPE Bot Loader",
                    MB_OK | MB_ICONERROR);
    }

    rpc.Stop();
    if (argv) LocalFree(argv);
    return loaded ? 0 : 1;
}
