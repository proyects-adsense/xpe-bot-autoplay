#include "xpe_internal/export.h"
#include "xpe_internal/runtime.h"

#include <Windows.h>

namespace {

DWORD WINAPI BootstrapThread(void* parameter) {
    auto module = static_cast<HMODULE>(parameter);
    auto& runtime = xpe::internal::Runtime::Instance();
    runtime.Start(module);
    runtime.WaitForStop();
    runtime.JoinWorkers();

    // The worker that owns the module performs the final unload only after
    // reader/panel cleanup. Process termination itself is left to the OS.
    if (runtime.ShouldSelfUnload()) {
        FreeLibraryAndExitThread(module, 0);
    }
    return 0;
}

}  // namespace

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID reserved) {
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(module);
        HANDLE thread = CreateThread(nullptr, 0, BootstrapThread, module, 0, nullptr);
        if (thread) CloseHandle(thread);
    } else if (reason == DLL_PROCESS_DETACH) {
        xpe::internal::Runtime::Instance().OnProcessDetach(reserved != nullptr);
    }
    return TRUE;
}

XPE_INTERNAL_API void XpeRequestUnload() {
    xpe::internal::Runtime::Instance().RequestStop(true);
}

XPE_INTERNAL_API int XpeRuntimeReady() {
    return xpe::internal::Runtime::Instance().Started() ? 1 : 0;
}
