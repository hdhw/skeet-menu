# skeet.vip 0.2 experimental internal build

This branch adds a Windows x64 D3D11 DLL to the menu reconstruction. The original menu-only version remains on `main`. The output file is `bin/skeet.vip.dll`.

The implemented ESP controls are **Activation type**, **Teammates**, **Dormant**, **Bounding box**, **Health bar**, **Name**, and **Distance** on the Visuals page. The box and name color swatches apply to those drawings.
If Activation type has a key assigned, ESP is active while that key is held; clear the binding for always-on activation. Player data must be available in the client.

Press **Insert** to show or hide the menu. Keyboard binding capture takes priority over that shortcut. The DLL saves configuration slots under `%LOCALAPPDATA%/skeet.vip/configs/`. Library hosts default to `configs/` in their current working directory and can override that folder with `skeet::SetConfigDirectory()`. The menu uses ordinary Win32 input; a game using relative mouse capture may constrain mouse interaction.

## Bunny hop and aim controls

Both gameplay features default to **off**. They act only with the game in the foreground, the menu closed, a living local player, and validated build/local-player data. Aim also requires a validated entity layout. They send ordinary mouse or Space events through `SendInput`; they do not write view angles or jump state into game memory.

- **Misc → Bunny hop:** enable the checkbox, then hold physical Space. The feature emits jump input on grounded transitions and releases its own jump input when disabled, paused, or shut down.
- **Legit → Aimbot → Enabled:** enable, then hold **Mouse 4** by default. Click the binding field to assign a keyboard key. Activation is hold-key only.
- **Maximum FOV:** 3 degrees by default, adjustable from 1 to 30 degrees. Selection uses angular distance from the crosshair.
- **Smooth aim:** 25% by default. Relative mouse input assumes the game's default `m_yaw` and `m_pitch` values of `0.022`; custom values change its response.
- **Target hitbox:** Head, Chest, Stomach, or Nearest selects approximate anchors derived from the player's collision box. These are not bone-exact hitboxes.
- **Spotted by you:** enabled by default. This checks the local player's bit in the target's spotted mask. It is a visibility approximation, not a raycast.

Recoil control, triggerbot, automatic fire, smoke checks, flash checks, and the remaining displayed features are not implemented.
Game chat and console focus are not detected; disable gameplay features while typing.

## Compatibility

The layout is pinned to **CS2 build 14201**, from offset data generated on **December 8, 2026**. ESP stops reading the client layout if the engine build differs or the required pointers cannot be validated. Entity entry stride is selected only after checking the known local controller and pawn against the candidate layouts; no layout is accepted without that witness.

The DLL reads client entity data and draws through a D3D11 Present hook. Version 0.2 scales completed draw data to the actual swap-chain buffer while keeping menu input in client coordinates. This addresses a reproduced mismatch when the window client area and render buffer have different dimensions.

The renderer and lifecycle can be checked in a separate D3D11 application with `LoadLibraryW`; this does not establish in-game compatibility. **New gameplay features and corrected projection require live CS2 testing. BlackBox/manual mapping has not been validated.** Correct initialization of this C++ DLL's runtime and thread state is required by any loader. No loader or injector is included.

## Validation performed

The version 0.2 Windows x64 Release DLL compiled with **zero warnings**. A separate D3D11 application loaded the DLL with `LoadLibraryW` and verified status 2 rendering, output render-target preservation, Insert close/reopen, swap-chain resize and target recreation, and status 4 shutdown. The test also verified restoration of the original window procedure and input forwarding, followed by continued frames.

The projection regression reproduced the old error with an 800 × 640 client and a 900 × 700 render buffer. The corrected DLL passed pixel-bound checks at both **900 × 700** and **1600 × 1280** while the client remained 800 × 640. The measured menu bounds were 79–820 and 140–1459 pixels respectively, matching the expected scaling.

Synthetic reader tests passed for uniquely validated `0x70` and `0x78` entity strides, ambiguous layouts and wrong-pawn rejection, guarded unreadable-memory access, front/behind-camera and NaN projection, bounds, and player names. These checks exercise synthetic memory and a separate renderer; they do not establish live feature behavior.

Gameplay tests replaced `SendInput` with a capture stub and checked denied menu/focus/build paths, physical Space tracking, owned jump release and retry, angular FOV, correction direction and bounds, smoothing, spotted-mask bit boundaries, and scene-owner validation. No test generated input into CS2.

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
Restart CS2 before loading an updated DLL to avoid multiple mapped instances.

## Offset provenance

Pinned upstream: [`a2x/cs2-dumper` commit `1ad41d1`](https://github.com/a2x/cs2-dumper/tree/1ad41d1083489663dfba419a0ca06cb2f9e27e96). See its [offsets](https://github.com/a2x/cs2-dumper/blob/1ad41d1083489663dfba419a0ca06cb2f9e27e96/output/offsets.json), [build metadata](https://github.com/a2x/cs2-dumper/blob/1ad41d1083489663dfba419a0ca06cb2f9e27e96/output/info.json), and [client schema](https://github.com/a2x/cs2-dumper/blob/1ad41d1083489663dfba419a0ca06cb2f9e27e96/output/client_dll.hpp).
