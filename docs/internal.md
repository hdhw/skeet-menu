# skeet.vip experimental internal build

This branch adds a Windows x64 D3D11 DLL to the menu reconstruction. The original menu-only version remains on `main`. The output file is `bin/skeet.vip.dll`.

The implemented ESP controls are **Activation type**, **Teammates**, **Dormant**, **Bounding box**, **Health bar**, **Name**, and **Distance** on the Visuals page. The box and name color swatches apply to those drawings. Other controls are local menu state and do not implement their displayed game features.
If Activation type has a key assigned, ESP is active while that key is held; clear the binding for always-on activation. Player data must be available in the client.

Press **Insert** to show or hide the menu. Keyboard binding capture takes priority over that shortcut. The DLL saves configuration slots under `%LOCALAPPDATA%/skeet.vip/configs/`. Library hosts default to `configs/` in their current working directory and can override that folder with `skeet::SetConfigDirectory()`. The menu uses ordinary Win32 input; a game using relative mouse capture may constrain mouse interaction.

## Compatibility

The layout is pinned to **CS2 build 14201**, from offset data generated on **December 8, 2026**. ESP stops reading the client layout if the engine build differs or the required pointers cannot be validated. Entity entry stride is selected only after checking the known local controller and pawn against the candidate layouts; no layout is accepted without that witness.

The DLL reads client entity data and draws through a D3D11 Present hook. It includes no loader, injector, or anti-cheat bypass. The renderer and lifecycle can be checked in a separate D3D11 application with `LoadLibraryW`; this does not establish in-game compatibility. **BlackBox/manual mapping has not been validated.** Correct initialization of this C++ DLL's runtime and thread state is required by any loader.

## Validation performed

The Windows x64 Release DLL compiled with **zero warnings**. A separate D3D11 application loaded the DLL with `LoadLibraryW` and verified status 2 rendering, output render-target preservation, Insert close/reopen, swap-chain resize and target recreation, and status 4 shutdown. The test also verified restoration of the original window procedure and input forwarding, followed by continued frames.

Synthetic reader tests passed for uniquely validated `0x70` and `0x78` entity strides, ambiguous layouts and wrong-pawn rejection, guarded unreadable-memory access, front/behind-camera and NaN projection, bounds, and player names. These checks exercise synthetic memory and a separate renderer. **Live CS2 ESP and BlackBox/manual mapping remain untested.**

## Build

Requirements: Windows x64, Visual Studio 2022 C++ Build Tools, Windows SDK, CMake tools, and Git.

Run `build-internal.bat` from the repository directory. The first configure downloads Dear ImGui **v1.91.9b** and MinHook **v1.3.4**, pinned to commit `c3fcafdc10146beb5919319d0683e44e3c30d537`. The DLL and dependency licenses are written to `bin/`. MSVC's runtime is linked statically.

Existing source checkouts can be supplied to avoid dependency downloads:

```bat
build-internal.bat -DIMGUI_DIR=C:/src/imgui -DMINHOOK_DIR=C:/src/minhook
```

Equivalent CMake commands:

```bat
cmake -S . -B build/internal -G "Visual Studio 17 2022" -A x64 -DSKEET_BUILD_INTERNAL=ON
cmake --build build/internal --config Release --target SkeetCS2 --parallel
```

## Lifecycle API

`SkeetStatus()` returns an unsigned 32-bit value:

| Value | Meaning |
| --- | --- |
| 0 | Bootstrap starting |
| 1 | Hooks installed; waiting for a suitable D3D11 swap chain |
| 2 | Rendering |
| 3 | Shutdown requested; waiting for rendering-thread cleanup |
| 4 | Inactive; hooks disabled |
| 5 | Initialization, rendering, or cleanup failed |

`SkeetShutdown()` requests cleanup. The renderer cleans up on the next selected swap chain Present; if that application stops presenting, cleanup waits. The DLL remains mapped until process exit, including after status 4, so retained callback/trampoline storage stays valid. Explicit unloading while callbacks can exist is unsupported.

## Offset provenance

Pinned upstream: [`a2x/cs2-dumper` commit `1ad41d1`](https://github.com/a2x/cs2-dumper/tree/1ad41d1083489663dfba419a0ca06cb2f9e27e96). See its [offsets](https://github.com/a2x/cs2-dumper/blob/1ad41d1083489663dfba419a0ca06cb2f9e27e96/output/offsets.json), [build metadata](https://github.com/a2x/cs2-dumper/blob/1ad41d1083489663dfba419a0ca06cb2f9e27e96/output/info.json), and [client schema](https://github.com/a2x/cs2-dumper/blob/1ad41d1083489663dfba419a0ca06cb2f9e27e96/output/client_dll.hpp).
