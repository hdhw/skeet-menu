#pragma once
#include <cstdint>
namespace cs2_features {
// Called only for hardware RAWINPUT keyboard events (hDevice != nullptr).
void OnRawKeyboard(unsigned virtual_key, bool down) noexcept;
void OnWindowKeyboard(unsigned virtual_key, bool down, std::uintptr_t extra_info) noexcept;
void Tick(bool menu_open, bool foreground);
void Shutdown() noexcept;
const char* StatusText() noexcept;
}
