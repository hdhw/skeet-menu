#pragma once
#include <cstdint>

// This host is specific to the Windows x64 D3D11 build. It has no loader or
// injection implementation. Shutdown disables the hooks and releases the UI;
// the module deliberately remains mapped until process exit.
namespace dx11_host {
enum class Status : std::uint32_t {
    starting = 0,
    hooks_installed = 1,   // Waiting for a visible in-process D3D11 swap chain.
    rendering = 2,
    shutdown_requested = 3, // Cleanup waits for the next target Present call.
    inactive = 4,
    failed = 5
};
void Run(void* module) noexcept;
void RequestShutdown() noexcept;
Status GetStatus() noexcept;
}

