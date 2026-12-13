#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include "dx11_host.h"

namespace {
DWORD WINAPI Bootstrap(void* module) {
    dx11_host::Run(module);
    return 0;
}
}

// These exports request/observe cleanup; neither export unmaps the DLL.
extern "C" __declspec(dllexport) void WINAPI SkeetShutdown() {
    dx11_host::RequestShutdown();
}
extern "C" __declspec(dllexport) unsigned long WINAPI SkeetStatus() {
    return static_cast<unsigned long>(dx11_host::GetStatus());
}

BOOL WINAPI DllMain(HINSTANCE module, DWORD reason, void*) {
    if (reason == DLL_PROCESS_ATTACH) {
        // Keep thread notifications enabled: this DLL uses the static CRT.
        // No renderer, hook, COM, or window API work is performed under the
        // loader lock. The worker runs after loader notifications complete.
        HANDLE thread = CreateThread(nullptr, 0, Bootstrap, module, 0, nullptr);
        if (!thread) return FALSE;
        CloseHandle(thread);
    }
    // Explicit unloading while callbacks exist is unsupported. At process
    // termination the OS owns teardown; do not wait or acquire locks here.
    return TRUE;
}

