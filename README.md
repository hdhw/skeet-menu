# skeet.vip · Dear ImGui / CS2 internal alpha

Classic green Skeet / Gamesense menu reconstruction for an existing Dear ImGui application. Fixed **660 × 560** layout, textured panels, rainbow trim, silhouette tabs, and custom controls.

This **`cs2-internal-esp`** branch also builds **`skeet.vip.dll`**, an experimental Windows x64 D3D11 internal version targeting **CS2 build 14201**. Version 0.2 adds bunny hop, a hold-key aimbot, and a fix for mismatched window/backbuffer projection. The original menu-only package is on [`main`](https://github.com/hdhw/skeet-menu/tree/main).

![Rage menu](docs/previews/rage.png)

## Internal DLL

Run `build-internal.bat` with Visual Studio 2022 C++ Build Tools, its CMake component, Windows SDK, and Git installed. It fetches pinned Dear ImGui and MinHook sources, then produces **`bin/skeet.vip.dll`** with a static MSVC runtime. You can also supply local sources:

```bat
build-internal.bat -DIMGUI_DIR=C:/src/imgui -DMINHOOK_DIR=C:/src/minhook
```

Press **Insert** to show or hide the menu. Enable **Misc → Bunny hop** and hold Space, or enable **Legit → Aimbot → Enabled** and hold Mouse 4. Both features default to off and pause while the menu is open or the game loses focus. The reader checks build **14201**, pinned to offset data generated **December 8, 2026**, and stops on incompatible or unvalidated layouts. Restart the game before loading a replacement DLL; the previous instance remains mapped. See [internal build details](docs/internal.md) for controls and limitations.

Active Visuals controls cover boxes, health bars, names, distance, teammates, and dormant filtering. Aim uses approximate collision-box anchors, angular FOV, smoothing, and an optional **Spotted by you** filter. The filter reads the game's spotted mask and does not perform a visibility raycast. Other menu features remain local UI state.

DLL configuration slots save under `%LOCALAPPDATA%/skeet.vip/configs/`.

Validation: the x64 Release DLL compiled without warnings and passed the separate D3D11 host's rendering, Insert, resize, state-restoration, and shutdown checks. The new projection regression passed with an 800 × 640 client and both 900 × 700 and 1600 × 1280 backbuffers. Synthetic tests cover layout validation, guarded reads, projection, bounds, and names. New gameplay features and corrected projection still require live CS2 testing; BlackBox/manual-map compatibility is not established by these checks.

Actual DLL output in the separate D3D11 test application:

![skeet.vip internal test host](docs/previews/internal.png)

## Menu integration

The three `src/` files can still be integrated into your own ImGui frame loop. The default CMake configuration builds only this menu library. The internal DLL is an optional target enabled with `SKEET_BUILD_INTERNAL=ON`.

- Eight pages: Rage, Legit, Anti-aim, Visuals, Misc, Skins, Players, Config.
- Interactive checkboxes, dropdowns, multi-selects, sliders, color pickers, and key bindings.
- Six local configuration slots. Library hosts default to `configs/` under their current working directory; `skeet::SetConfigDirectory()` selects another folder.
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
