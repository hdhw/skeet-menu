# Skeet Menu · Dear ImGui

Classic green Skeet / Gamesense menu reconstruction for an existing Dear ImGui application. Fixed **660 × 560** layout, textured panels, rainbow trim, silhouette tabs, and custom controls.

![Rage menu](docs/previews/rage.png)

## Menu only

Three source files. No application entry point, executable, window creation, graphics backend, or bundled Dear ImGui. Add the menu to your own ImGui frame loop. Controls update local UI state; game behavior is not implemented.

- Eight pages: Rage, Legit, Anti-aim, Visuals, Misc, Skins, Players, Config.
- Interactive checkboxes, dropdowns, multi-selects, sliders, color pickers, and key bindings.
- Six local configuration slots, saved under the host process's current working directory in `configs/`.
- Drag empty areas of the frame to move the menu.

## Integration

Requires **C++17** and Dear ImGui. Tested against **v1.91.9b**. The host owns its ImGui context, input handling, renderer, and menu visibility.

Copy `src/skeet_menu.cpp`, `src/skeet_menu.h`, and `src/sidebar_icons.h` into your project. Compile `skeet_menu.cpp` with your ImGui include directory.

```cpp
#include "imgui.h"
#include "skeet_menu.h"

// After creating the ImGui context, before building/uploading its font atlas:
ImGui::CreateContext();
skeet::InitializeFonts();

// In the host's frame loop, after backend NewFrame calls:
ImGui::NewFrame();
static bool menu_open = true;
if (menu_open)
    skeet::Render(&menu_open);
ImGui::Render();
// Submit ImGui::GetDrawData() through the host's renderer.
```

`InitializeFonts()` loads Tahoma from the Windows installation when available; font files are not bundled. Other systems fall back to the default ImGui font. Previews use Windows Tahoma at the menu's original pixel size.

Click `[-]` to assign a keyboard binding. Backspace or Delete clears it; right-click opens the clear option. Hosts with global keyboard shortcuts can check `skeet::IsBindingKey()` before handling a key.

### CMake

When your application already exposes an `imgui` target:

```cmake
add_subdirectory(path/to/skeet-menu)
target_link_libraries(your_app PRIVATE skeet::menu)
```

Or supply a Dear ImGui source checkout; the library builds its core files without any platform backend:

```sh
cmake -S . -B build -DIMGUI_DIR=/path/to/imgui
cmake --build build --config Release
```

## Previews

These are actual ImGui renders, tightly framed to the menu at 660 × 560 pixels.

| Legit | Anti-aim |
| --- | --- |
| ![Legit](docs/previews/legit.png) | ![Anti-aim](docs/previews/anti-aim.png) |

| Visuals | Misc |
| --- | --- |
| ![Visuals](docs/previews/visuals.png) | ![Misc](docs/previews/misc.png) |

| Skins | Players |
| --- | --- |
| ![Skins](docs/previews/skins.png) | ![Players](docs/previews/players.png) |

![Configuration](docs/previews/config.png)

## Attribution

Independent visual reconstruction. See [ATTRIBUTION.md](ATTRIBUTION.md) for the reference and sampled silhouette credits, and [LICENSE](LICENSE) for the original implementation's license. Exact pixel parity across versions, fonts, and display scales is not guaranteed.
