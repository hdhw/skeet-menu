#pragma once
#include <filesystem>

// Call InitializeFonts once after ImGui::CreateContext, before renderer init.
// Fonts are scoped to Render; the host's default font is preserved.
// Call Render between ImGui::NewFrame() and ImGui::Render(). No backend dependency.
namespace skeet {
void InitializeFonts();
void Render(bool* open = nullptr);
bool IsBindingKey();
// The internal host consumes this snapshot on its render thread.
struct EspSettings {
    bool enabled = true, teammates = false, dormant = false;
    bool box = true, health = true, name = true, distance = false;
    float box_color[3] = {.61f, .75f, .22f};
    float name_color[3] = {.61f, .75f, .22f};
};
EspSettings GetEspSettings();
// Defaults to configs/ for library hosts; the DLL supplies a per-user folder.
void SetConfigDirectory(const std::filesystem::path& directory);
}
