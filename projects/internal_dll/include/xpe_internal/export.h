#pragma once

#if defined(_WIN32)
#define XPE_INTERNAL_API extern "C" __declspec(dllexport)
#else
#define XPE_INTERNAL_API extern "C"
#endif

// The loader calls this contract instead of freeing the module while its
// worker threads may still be executing. The bootstrap thread owns final
// cleanup and self-unload.
XPE_INTERNAL_API void XpeRequestUnload();
XPE_INTERNAL_API int XpeRuntimeReady();
