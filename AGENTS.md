# AGENTS.md — Command & Conquer: Generals & Zero Hour (Linux Native Port)

## Project Overview

This repository is a fork of Electronic Arts' open-source release of **Command & Conquer: Generals** and **Command & Conquer: Generals – Zero Hour** (`electronicarts/CnC_Generals_Zero_Hour`), licensed under **GPL v3** (with EA's additional terms in `LICENSE.md`).

**Primary Goal:** Port the engine and game runtime from legacy Win32 / Visual Studio 6 / DirectX 8 to **Linux Native** (x86_64, modern C++17, CMake + Ninja).

- **Primary porting target:** `GeneralsMD/` (Zero Hour v1.04 — superset codebase).
- **Secondary target:** `Generals/` (base Generals v1.08 — separate full copy of the engine; mirror portable fixes there once stabilized).
- **Game assets:** Not included in this repository. Runtime testing requires user-owned game data files (from Steam or EA App) placed under `GeneralsMD/Run/` (or `Generals/Run/`).

---

## Repository Structure

```text
.
├── CMakeLists.txt              # Root Linux native CMake build system
├── CMakePresets.json           # Ninja presets for GCC & Clang (Debug / RelWithDebInfo)
├── cmake/
│   └── PlatformLinux.cmake     # Linux compiler flags & native dependency discovery
├── GeneralsMD/                 # Zero Hour (expansion, primary target)
│   ├── Code/
│   │   ├── Main/               # Application entry point (WinMain.cpp)
│   │   ├── GameEngine/         # Core simulation & engine (Common, GameLogic, GameClient, GameNetwork)
│   │   ├── GameEngineDevice/   # Platform backends (Win32Device, W3DDevice, MilesAudioDevice, VideoDevice)
│   │   ├── Libraries/          # Shared headers & libs (WWVegas, Compression, WPAudio, debug, profile, etc.)
│   │   ├── Tools/              # Auxiliary tools (WorldBuilder, GUIEdit, ImagePacker, MapCacheBuilder, etc.)
│   │   └── RTS.dsw / RTS.dsp   # Original Visual Studio 6 workspace & project definitions (reference only)
│   └── Run/                    # Runtime output / user-supplied game assets directory
├── Generals/                   # Base C&C Generals (mirrors GeneralsMD/ layout)
├── LICENSE.md                  # GPL v3 + EA additional terms
├── README.md                   # Original EA release notes & dependency list
└── stlport.diff                # Historical STLport 4.5.3 patch (obsolete once moved to C++17 STL)
```

### Core Engine Subsystems (`GeneralsMD/Code/`)

| Module | Path | Role |
|---|---|---|
| **Base Types & Lib Headers** | `Libraries/Include/Lib/` | Fundamental types (`BaseType.h`), math/trig helpers |
| **Compression** | `Libraries/Source/Compression/` | `CompressionManager`, EAC codecs (`RefPack`, `Huffman`, `BTree`), ZLib (stripped), LZH (stripped) |
| **WWVegas** | `Libraries/Source/WWVegas/` | Westwood 3D engine libraries: `WWLib`, `WWMath`, `WWDebug`, `WWSaveLoad`, `Wwutil`, `WW3D2` (DX8 renderer), `WWAudio`, `WWDownload`, `wwshade` |
| **GameEngine** | `GameEngine/` | Platform-independent (in theory) RTS engine: `Common` (INI, memory, strings, filesystem interfaces, audio interfaces), `GameLogic` (simulation, AI, objects, scripting), `GameClient` (UI, drawables, input, terrain), `GameNetwork` (LAN/online) |
| **GameEngineDevice** | `GameEngineDevice/` | Concrete device implementations: `Win32Device` (OS, files, `.BIG` archives, DirectInput mouse/keyboard), `W3DDevice` (WW3D2 integration), `MilesAudioDevice`, `VideoDevice/Bink` |
| **Main** | `Main/` | Entry point (`WinMain.cpp`), window creation, message pump |

---

## Build System & Commands

The Linux build uses **CMake (>= 3.22)** and **Ninja**, with presets in `CMakePresets.json` (supported directly by CLI and CLion). `CMAKE_EXPORT_COMPILE_COMMANDS=ON` is enabled for IDE/LSP indexing.

### Configure & Build

```bash
# GCC Debug (default Zero Hour portable targets)
cmake --preset linux-debug
cmake --build --preset linux-debug

# Clang Debug
cmake --preset linux-clang-debug
cmake --build --preset linux-clang-debug

# Include base Generals targets as well
cmake --preset linux-debug -DCNC_BUILD_GENERALS=ON
cmake --build --preset linux-debug
```

Available presets: `linux-debug`, `linux-release`, `linux-clang-debug`, `linux-clang-release`.

### CMake Options

| Option | Default | Description |
|---|---|---|
| `CNC_BUILD_ZERO_HOUR` | `ON` | Enable `GeneralsMD/` targets |
| `CNC_BUILD_GENERALS` | `OFF` | Enable `Generals/` targets |
| `CNC_BUILD_TOOLS` | `OFF` | Enable auxiliary tools under `Code/Tools/` |
| `CNC_BUILD_PORTABLE_MODULES` | `ON` | Build already-portable Linux native modules (currently EAC compression: `zh_compression_eac`, `gen_compression_eac`) |

### Linux System Dependencies

`cmake/PlatformLinux.cmake` probes system libraries at configure time:

- **Required today:** `Threads`, `ZLIB` (replaces stripped `Compression/ZLib`).
- **Recommended for upcoming phases:**
  - **Windowing / Input:** `libsdl2-dev` or `libsdl3-dev` *(install before starting `LinuxDevice`)*
  - **Graphics:** OpenGL (`libgl-dev`) and/or Vulkan (`libvulkan-dev`)
  - **Audio:** OpenAL Soft (`libopenal-dev`)
  - **Video:** FFmpeg (`libavcodec-dev`, `libavformat-dev`, `libavutil-dev`, `libswresample-dev`)

---

## Stripped / Legacy Dependencies & Linux Replacement Plan

The upstream EA release stripped third-party proprietary SDKs (leaving `.gitignore` placeholders) and relies on Win32 APIs. Reference mapping for the Linux port:

| Legacy Dependency | Original Location | Linux Native Strategy |
|---|---|---|
| **DirectX 8/9 SDK** | `Libraries/Source/DX90SDK/`, `WW3D2/`, `W3DDevice/` | Abstract DX8 wrapper (`dx8wrapper.cpp`, shaders, buffers, textures) onto **OpenGL / Vulkan / SDL_gpu** (or a clean RHI) |
| **Win32 API & DirectInput** | `Main/WinMain.cpp`, `GameEngineDevice/Source/Win32Device/` | Replace with **SDL2/SDL3** (window, event loop, keyboard, mouse) + **POSIX** (files, `.BIG` I/O, threads, timers, sockets) |
| **RAD Miles Sound System** | `WWVegas/Miles6/`, `MilesAudioDevice/`, `WPAudio/Asimp3` | Implement an **OpenAL Soft** `AudioManager` backend (decoding WAV/MP3 via FFmpeg or lightweight decoder) |
| **RAD Bink SDK** | `GameEngineDevice/Source/VideoDevice/Bink/` | Implement an **FFmpeg** video player (FFmpeg decodes `.bik`) or no-op stub during early bring-up |
| **STLport 4.5.3** | `Libraries/Source/STLport-4.5.3/`, `STLTypedefs.h` | Replace with standard **C++17 STL** (`<unordered_map>` instead of `<hash_map>`, standard headers) |
| **ZLib 1.1.4** | `Libraries/Source/Compression/ZLib/` | Link system `ZLIB::ZLIB` |
| **LZH-Light 1.0** | `Libraries/Source/Compression/LZHCompress/` | Replace with open-source LZH implementation or guard out if unused by game assets |
| **SafeDisc / Copy Protection** | `GameEngine/Include/Common/SafeDisc/`, `CopyProtection` | Stub / remove |
| **GameSpy SDK & Browser** | `Libraries/Source/GameSpy/`, `EABrowserDispatch/`, `WOLBrowser/` | Stub out initially for offline/skirmish/LAN; revisit networking later |
| **3DSMax 4 SDK, NVASM, BYTEmark** | `max4sdk/`, `Tools/NVASM/`, `Benchmark/` | Skip/stub (art-pipeline tools and legacy benchmarks are not required for gameplay) |

---

## Critical Porting Pitfalls in This Codebase

Keep these concrete codebase issues in mind when porting any module:

1. **Case-Sensitive Filesystem & Backslash `#include`s:**
   - There are ~225 `#include` directives using backslashes (`\`) and mixed-case header names that do not match the actual filename on Linux (e.g., `PreRTS.h` includes `"Lib/Basetype.h"` while the file is `BaseType.h`). Normalize include paths to `/` and exact filename casing.
   - Runtime game paths (`data\Generals.str`, `Data\INI\...`, `.big` archive lookups) expect case-insensitive matching — implement case-insensitive path resolution in the Linux `LocalFileSystem` and `BIGFileSystem`.
2. **LP64 (64-bit Linux) vs ILP32 (32-bit Win32):**
   - On Linux x86_64, pointers and `long` are **8 bytes** (on Win32 both were 4 bytes).
   - Never cast pointers to `int`/`unsigned int` (use `intptr_t`/`ptrdiff_t` or pointer arithmetic).
   - Audit fixed-width binary formats (`.big`, `.w3d`, `.map`, `.sav`, `.rep`, network packets) and type aliases (`Int`, `UnsignedInt`, `DWORD`, `LONG`) so on-disk/wire structs remain exact 32-bit widths (`int32_t` / `uint32_t`).
   - Check architecture `#ifdef` guards that only test `__i386__` or `_MSC_VER` (e.g., `gimex.h`) so x86_64/little-endian Linux doesn't silently fall into big-endian Mac/GameCube branches.
3. **MSVC Inline Assembly (`__asm` / `_asm`):**
   - ~146 occurrences (starting in `BaseType.h` with `fast_float2long_round` / `fast_float_trunc`, plus `WWMath` and `WWLib`). Replace with portable C++ / `<cmath>` / compiler intrinsics while being mindful of rounding behavior.
4. **Legacy C++98 / VC6 Idioms:**
   - `for (int i = ...)` loop variable reuse outside the loop scope, missing `typename` in dependent template names, pre-standard `<fstream.h>`, MSVC-specific `__int64`, `__forceinline`, `__cdecl`, `#pragma warning(...)`, and Windows `min`/`max` macro collisions.
5. **Custom Global `operator new` & Memory Pools:**
   - `WWLib/always.h` and `GameEngine/Include/Common/GameMemory.h` declare custom global `operator new`/`delete` overloads and memory pools (`W3DMPO`). Ensure C++17 `noexcept` / sized-deallocation compatibility and avoid clashes with system libraries (SDL, OpenAL, GL/Vulkan).
6. **Simulation Determinism:**
   - `GameLogic` uses deterministic lockstep simulation (for replays and multiplayer CRC checks). Keep RNG and math changes deterministic and well-tested when replacing x87 FPU code.

---

## Phased Porting Roadmap

See [docs/LINUX_MIGRATION_PLAN.md](docs/LINUX_MIGRATION_PLAN.md) for the full codebase audit, subsystem-by-subsystem replacement details, and phase exit gates.

- **Phase 0 (Complete):** Repository setup, CMake + Ninja + presets (`GCC` & `Clang`), EAC compression codecs (`zh_compression_eac` / `gen_compression_eac`) building cleanly on Linux x86_64.
- **Phase 1 (Complete) — Foundation & Portability Layer:** Normalized backslash & case-mismatched includes (`scripts/check_includes.py`), added `Platform/PlatformCompat.h` (`cnc_platform`), ported `BaseType.h`, `PreRTS.h`, `STLTypedefs.h` (STLport -> C++17 STL), wired `Compression` (`zh_compression` / `gen_compression` with EAC + system `ZLIB`), and added CTest verification.
- **Phase 2 (Complete) — Core `WWVegas` Libraries:** Ported `WWDebug`, `WWLib` (62 runtime sources), `WWMath` (35 sources), `WWSaveLoad` (12 sources), and `Wwutil` (2 sources) into `zh_ww*` with zero warnings and passing whole-archive CTest & ASan/UBSan suites on GCC & Clang.
- **Phase 3 (Complete) — Headless `GameEngine`:** Ported all 564 runtime `GameEngine` sources (`Common` 129, `GameLogic` 259, `GameClient` 145, `GameNetwork` 31 + `GameSpyLinuxStubs`) into `zh_gameengine` with POSIX sockets, UTF-16LE `.csf`/wire/Xfer conversion, 16-byte aligned `GameMemory`, and passing CTests on GCC & Clang.
- **Phase 4 (Complete) — `LinuxDevice` & Entry Point:** Implemented `LinuxLocalFile*`, `LinuxBIGFile*` (case-insensitive + `"BIGF"`/`"BIG4"`), `LinuxCDManager`, `LinuxOSDisplay`, `OpenALAudioManager` (OpenAL Soft + FFmpeg `AVIOContext`/`libswresample`), `FFmpegVideoPlayer` (FFmpeg + built-in YUV->RGB), `SDLKeyboard`/`SDLMouse`, `LinuxGameEngine`, and `Main/LinuxMain.cpp` (`flock` lock), passing 13/13 CTests on GCC & Clang.
- **Phase 5 (Complete) — Renderer (`WW3D2`, `wwshade`, `W3DDevice`, `zh_rts`):** Implemented OpenGL 3.3 Core (`libepoxy`) + `D3D8Compat` backend (`cnc_render_backend`) with GLSL 330 ubershader and native `.DDS`/`.TGA`/`.BMP` loading, ported 109 `WW3D2` + 23 `wwshade` + 91 `W3DDevice` sources with FreeType 2 + Fontconfig font rasterization, wired `W3DLinuxGameEngine`, and linked the complete `zh_rts` Linux x86_64 executable passing 19/19 CTests on GCC & Clang.
- **Phase 6 (Code & Build Parity Complete; Live Asset Bring-Up Remaining) — Bring-Up & Parity:** Added `linux-asan-debug`/`linux-clang-asan-debug` & `testPresets` in `CMakePresets.json`, verified 18/18 CTests across GCC/Clang Release (`-O2 -DNDEBUG`) and ASan+UBSan (fixing 8 latent engine bugs), and mirrored Phases 2–5 & 7 to base `Generals/` (`gen_ww*`, `gen_ww3d2`, `gen_gameengine`, `gen_linux_device`, `gen_w3ddevice`, `gen_rts`) passing **34/34 dual-game CTests** with zero warnings on GCC 15.2 & Clang 21.1.8 (`CNC_BUILD_GENERALS=ON`). Remaining item: live runtime gameplay verification once `libsdl2-dev`/`libsdl3-dev` and user-owned `.big`/`Data/` assets are placed in `GeneralsMD/Run/` and `Generals/Run/`.
- **Phase 7 (Complete for Zero Hour & Base Generals) — 4K / Widescreen & Modern Graphics Settings (Faithful):** Removed 4:3 mode lock (`W3DDisplay.cpp`, `WOLWelcomeMenu.cpp`), implemented Hor+ camera FOV & dynamic viewport aspect (`W3DView.cpp`), vertical 4K font scaling & 2048×2048 FreeType atlases (`GlobalLanguage.cpp`, `render2dsentence.cpp`), scaled shadow/water targets & HiDPI cursor scaling, opt-in `Options.ini` modern graphics controls (`DisplayMode`, `MonitorIndex`, `UIScale`, `MSAA`, `AnisotropicFiltering`, `VSync`, `ShadowTargetScale`), modern GPU `STATIC_GAME_LOD_HIGH` detection (`GameLOD.cpp`), and `zh_test_phase7_4k_modern`/`gen_test_phase7_4k_modern` passing **34/34 dual-game CTests** on GCC & Clang.

---

## Working Conventions for Agents

- **Git workflow:** Create a dedicated local branch per feature/porting milestone (e.g., `port-wwlib`, `port-compression`). Never push or open PRs unless explicitly instructed. `upstream` points to `electronicarts/CnC_Generals_Zero_Hour`.
- **Keep legacy `.dsp`/`.dsw` intact** as ground-truth reference for original source file lists, include paths, and preprocessor defines (`_DEBUG`, `_INTERNAL`, `_RELEASE`, `Z_PREFIX`, etc.).
- **Prefer clean platform boundaries:** Put new Linux-specific implementations in dedicated files/directories (e.g., `GameEngineDevice/*/LinuxDevice/`) and guard inline platform differences with `CNC_PLATFORM_LINUX` / `_WIN32`.
- **Verify every change** with `cmake --build --preset linux-debug` (and `linux-clang-debug` when touching headers or portability code) before committing.
- **No external proprietary SDKs or copyrighted assets** should ever be committed to the repository.
