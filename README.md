# Until The World Wakes

C++20 / Vulkan 1.1 / SDL3 voxel game. Windows and Android build from this one tree.

## Walkable test environment

The current build is a small fixed test level (48 x 24 x 48 blocks): an unlit textured voxel pass with depth, one indexed draw for the whole map, and a 2D overlay for the crosshair and touch controls. Landmarks are a central stone tower with ore bands and a walk-in doorway, a colonnade of pillars at increasing heights, a grass plateau with a three-step staircase, a dirt mound, an ore outcrop, and a sand beach with a pit and a pyramid. You spawn on the north side facing the tower (+Z).

### Controls

| | Windows | Android |
| --- | --- | --- |
| Move | WASD | Left side of the screen: the stick appears under your thumb |
| Look | Mouse (captured) | Drag anywhere on the right side |
| Jump | Space | Round button, bottom right |
| Mouse | Esc frees it, Esc again quits, click to recapture | |
| Quit | Close the window | Back button |

A gamepad works on both platforms: left stick to move, right stick to look, South/A to jump. Move, look and jump can be used at the same time with multitouch. The controls are also written to the log at startup.

## Building

Run this command to build both platforms:

```
powershell -NoProfile -ExecutionPolicy Bypass -File scripts\build_all.ps1 [-Config Release|Debug] [-SkipWindows] [-SkipAndroid] [-CopyTo <dir>]
```

- Windows: `dist\windows\UntilTheWorldWakes-<ver>-windows-x64.zip` contains the exe, `assets\` and a README. The MSVC runtime and SDL are statically linked. The only external dependency is the GPU driver's Vulkan loader (`vulkan-1.dll`).
- Android: `dist\android\UntilTheWorldWakes-<ver>-<config>-arm64.apk` targets arm64-v8a. It is signed with the debug key, so you can sideload it with `adb install -r`.
- Intermediate files go to `%UTWW_BUILD_ROOT%` (default `C:\Dev\build\utww`), outside OneDrive. This includes Gradle's native `.cxx` staging. Gradle output goes to `gradle-<task>.log` there, and the script tails it while the build runs.
- SDL 3.4.22 comes from `C:/Dev/deps/SDL` if that folder exists, otherwise it is fetched from git.

## Assets

All runtime files live in `assets/` and the same bytes ship on both platforms:

- Windows: CMake copies `assets/` next to the exe. The game loads files relative to the exe (`SDL_GetBasePath()`), so the working directory doesn't matter.
- Android: `android/app/build.gradle` uses `assets/` as the APK asset root (`sourceSets.main.assets.srcDirs`). Files are read with `SDL_IOFromFile`/`SDL_LoadFile`, which read APK assets.

Asset names are always relative, for example `textures/blocks/grass.png` (see `src/core/assets.*`).

### Block textures

`assets/textures/blocks/*.png` are the Mountain Craft Terrain 01 atlases, committed unchanged except for renames (`raw-stone` is now `stone` and `ore-template` is now `ore`). Each atlas is 64x32 and holds six 16x16 face tiles:

| col 0 | col 1 | col 2 | col 3 |
| --- | --- | --- | --- |
| top (+Y) | bottom (-Y) | left (-X) | padding |
| right (+X) | front (-Z) | back (+Z) | padding |

At load time each tile becomes one layer of a Vulkan 2D texture array (material x 6 faces), so tiles can't bleed into each other. Sampling uses nearest filtering with box-filtered mips. Side tiles are mapped with image-up = world-up.

The loader checks the image size and that the face tiles are opaque. If an atlas is missing or bad, it is replaced by a magenta checker, the problem is logged, and a warning message box appears. If a shader is missing or invalid, the game stops with an error message box. PNGs are decoded with SDL 3.4's built-in `SDL_LoadPNG_IO` (stb_image based), so no separate decoder is vendored.

### Shaders

The GLSL sources are in `shaders/`. The compiled SPIR-V in `assets/shaders/*.spv` is committed, so neither platform build needs a shader compiler, and Gradle and CMake package identical bytecode. To regenerate the SPIR-V, run `scripts\compile_shaders.ps1`. It uses glslc from `%VULKAN_SDK%\Bin`, or from the NDK's `shader-tools` folder as a fallback. `build_all.ps1` runs it automatically.

Vertex format (`BlockVertex`, 28 bytes): position, uv in tile units, texture layer, face id, a light byte and two reserved bytes. The light byte is always 255 for now (unlit). It is a placeholder for vertex lighting and AO later.

## Test hooks

These environment variables are for smoke tests:

- `UTWW_VALIDATION=1` enables `VK_LAYER_KHRONOS_validation` in release builds. Debug builds always enable it when the layer is available. The error count is logged at exit.
- `UTWW_AUTOQUIT=<s>` quits after `s` seconds.
- `UTWW_AUTOWALK=<s>` walks forward for `s` seconds and logs the position once per second.
- `UTWW_SPAWN=x,y,z,yawDeg,pitchDeg` overrides the start position and view.
- `UTWW_SHOW_TOUCH=1` shows the touch overlay on desktop.

On Windows the exe uses the GUI subsystem. Run it from a terminal (or redirect stderr) to see the log.
