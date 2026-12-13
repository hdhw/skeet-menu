# skeet.vip · Dear ImGui / CS2 internal alpha

Classic green Skeet / Gamesense menu reconstruction for an existing Dear ImGui application. Fixed **660 × 560** layout, textured panels, rainbow trim, silhouette tabs, and custom controls.

This **`cs2-internal-esp`** branch also builds **`skeet.vip.dll`**, an experimental Windows x64 D3D11 internal version targeting **CS2 build 14201**. Active Visuals controls cover player boxes, health bars, names, distance, teammates, and dormant filtering. The other menu pages remain UI controls. The original menu-only package is on [`main`](https://github.com/hdhw/skeet-menu/tree/main).

![Rage menu](docs/previews/rage.png)

## Internal DLL

Run `build-internal.bat` with Visual Studio 2022 C++ Build Tools, its CMake component, Windows SDK, and Git installed. It fetches pinned Dear ImGui and MinHook sources, then produces **`bin/skeet.vip.dll`** with a static MSVC runtime. You can also supply local sources:

```bat
build-internal.bat -DIMGUI_DIR=C:/src/imgui -DMINHOOK_DIR=C:/src/minhook
```

Press **Insert** to show or hide the menu. The ESP reader checks build **14201**, pinned to offset data generated **December 8, 2026**, and stops on incompatible or unvalidated layouts. The DLL has not been validated with BlackBox/manual mapping or in CS2. See [internal build details](docs/internal.md) for dependencies, limitations, and the shutdown/status exports.

DLL configuration slots save under `%LOCALAPPDATA%/skeet.vip/configs/`.

Validation: the x64 Release DLL compiled with no warnings. A separate D3D11 test application loaded it with `LoadLibraryW` and passed rendering, Insert close/reopen, resize, render-target preservation, and shutdown checks. Synthetic reader tests covered layout validation, unreadable memory, projection, bounds, and names. These checks do not validate live CS2 data or BlackBox/manual mapping.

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
