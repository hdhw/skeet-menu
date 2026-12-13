#pragma once

// Call InitializeFonts once after ImGui::CreateContext, before renderer init.
// Fonts are scoped to Render; the host's default font is preserved.
// Call Render between ImGui::NewFrame() and ImGui::Render(). No backend dependency.
namespace skeet {
void InitializeFonts();
void Render(bool* open = nullptr);
bool IsBindingKey();
}
