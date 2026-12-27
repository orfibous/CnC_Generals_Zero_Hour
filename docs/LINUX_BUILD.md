# Linux Native Build & Run Guide — C&C: Generals & Zero Hour

This guide covers installing dependencies, building **Command & Conquer: Generals – Zero Hour (`zh_rts`)** and **Command & Conquer: Generals (`gen_rts`)** natively on Linux (`x86_64`), running the test suite, installing your game assets, and launching the games.

---

## 1. Install Linux Dependencies

### Ubuntu / Debian
```bash
sudo apt update
sudo apt install -y \
  build-essential cmake ninja-build pkg-config python3 \
  zlib1g-dev \
  libgl-dev libepoxy-dev \
  libfreetype-dev libfontconfig1-dev \
  libopenal-dev \
  libavcodec-dev libavformat-dev libavutil-dev libswresample-dev \
  libsdl2-dev
```
*(Optional: install `clang` for Clang presets, or `libsdl3-dev` instead of `libsdl2-dev` if available on your distro. Without SDL headers the binaries still build and pass headless tests, but an interactive desktop window requires `libsdl2-dev` or `libsdl3-dev`.)*

### Fedora
```bash
sudo dnf install -y \
  gcc-c++ cmake ninja-build pkgconf-pkg-config python3 \
  zlib-devel mesa-libGL-devel libepoxy-devel \
  freetype-devel fontconfig-devel \
  openal-soft-devel ffmpeg-free-devel \
  SDL2-devel
```

### Arch Linux
```bash
sudo pacman -S --needed \
  base-devel cmake ninja pkgconf python \
  zlib libglvnd libepoxy \
  freetype2 fontconfig \
  openal ffmpeg \
  sdl2
```

---

## 2. Configure & Build

The repository ships Ninja presets in [`CMakePresets.json`](../CMakePresets.json):

| Preset | Compiler | Build Type | Notes |
|---|---|---|---|
| `linux-release` | GCC | `RelWithDebInfo` (`-O2`) | Recommended for playing |
| `linux-debug` | GCC | `Debug` | Development & debugging |
| `linux-clang-release` | Clang | `RelWithDebInfo` (`-O2`) | Clang release build |
| `linux-clang-debug` | Clang | `Debug` | Clang debug build |
| `linux-asan-debug` | GCC | `Debug` + ASan/UBSan | Memory & UB verification |
| `linux-clang-asan-debug` | Clang | `Debug` + ASan/UBSan | Clang sanitizer build |

### Build Zero Hour (`zh_rts`) — Default
```bash
cmake --preset linux-release
cmake --build --preset linux-release -j "$(nproc)"
```

### Build Both Zero Hour (`zh_rts`) and Base Generals (`gen_rts`)
```bash
cmake --preset linux-release -DCNC_BUILD_GENERALS=ON
cmake --build --preset linux-release -j "$(nproc)"
```

Confirm CMake reports `SDL (window/input replacement) : FOUND (SDL2)` (or `SDL3`) during configure, and verify the binaries:
```bash
./build/linux-release/zh_rts --version
# Command & Conquer: Generals - Zero Hour v1.04 (Linux Native x86_64, OpenGL 3.3 Core)

./build/linux-release/gen_rts --version
# Command & Conquer: Generals v1.08 (Linux Native x86_64, OpenGL 3.3 Core)
```

---

## 3. Run the Test Suite (CTest)

```bash
# Zero Hour suite (18 tests)
ctest --preset linux-release

# Full dual-game suite (34 tests when configured with -DCNC_BUILD_GENERALS=ON)
ctest --test-dir build/linux-release --output-on-failure

# Sanitizer suite (ASan + UBSan)
cmake --preset linux-asan-debug
cmake --build --preset linux-asan-debug -j "$(nproc)"
ctest --preset linux-asan-debug
```

---

## 4. Install Game Assets

This repository contains source code only; game assets are not included. Copy the `.big` archives and `Data/` folder from your own legal copy (Steam or EA App) into the corresponding `Run/` directory:

- **Zero Hour:** `GeneralsMD/Run/` (all `*.big` archives such as `INIZH.big`, `TerrainZH.big`, `TexturesZH.big`, `AudioZH.big`, `MusicZH.big`, `SpeechZH.big`, `EnglishZH.big`, `W3DZH.big`, `WindowZH.big`, `MapsZH.big`, plus `Data/`).
- **Base Generals:** `Generals/Run/` (all base `*.big` archives plus `Data/`).

> **Note:** On Linux, both `LinuxLocalFileSystem` and `LinuxBIGFileSystem` automatically normalize `\` to `/` and resolve filenames case-insensitively, so you do not need to rename files inside `Run/` or `.big` archives.

---

## 5. Launch the Game

Run the executable with its working directory set to the game's `Run/` directory so relative asset paths (`Data/`, `*.big`) resolve cleanly:

### Zero Hour
```bash
cd GeneralsMD/Run

# Recommended first boot (windowed, skip intro videos & 3D shellmap)
../../build/linux-release/zh_rts -win -quickstart -noshellmap

# Full experience (uses Options.ini display mode, shellmap, and intro videos)
../../build/linux-release/zh_rts
```

### Base Generals
```bash
cd Generals/Run

# Recommended first boot
../../build/linux-release/gen_rts -win -quickstart -noshellmap

# Full experience
../../build/linux-release/gen_rts
```

### Common Command-Line Flags
| Flag | Effect |
|---|---|
| `--version` / `-version` | Print version and exit without loading assets |
| `-win` | Force windowed mode |
| `-xres <W> -yres <H>` | Override resolution (e.g. `-xres 3840 -yres 2160`) |
| `-quickstart` | Skip startup splash/logo videos |
| `-noshellmap` | Disable animated 3D main menu background |
| `-mod <path>` | Load an extra `.big` archive or mod directory |

---

## 6. Configuration Paths & 4K / Modern Graphics Settings

Runtime config and user data follow the XDG Base Directory specification:

| Game | Registry INI (`XDG_CONFIG_HOME`) | User Data / Saves / `Options.ini` (`XDG_DATA_HOME`) |
|---|---|---|
| **Zero Hour** | `~/.config/CnCGeneralsZeroHour/registry.ini` | `~/.local/share/CnCGeneralsZeroHour/` |
| **Base Generals** | `~/.config/CnCGenerals/registry.ini` | `~/.local/share/CnCGenerals/` |

*(Set `CNC_REGISTRY_PATH=/path/to/registry.ini` to override the registry INI path.)*

### Optional Modern `Options.ini` Settings
All original `Options.ini` keys remain 100% compatible. The Linux port also supports these opt-in modern display and rendering keys without altering gameplay or multiplayer/replay determinism:

```ini
Resolution = 3840 2160
DisplayMode = 0           ; 0 = Borderless Fullscreen (default), 1 = Exclusive Fullscreen, 2 = Windowed
MonitorIndex = 0          ; Display index on multi-monitor setups
UIScale = 0.0             ; 0.0 = Auto (vertical DPI-aware), or explicit scale 1.0 - 2.0
AntiAliasing = 4          ; MSAA samples: 0, 2, 4, or 8
AnisotropicFiltering = 16 ; Texture anisotropy: 0, 2, 4, 8, or 16
VSync = 1                 ; 0 = Off, 1 = On, 2 = Adaptive
ShadowTargetScale = 2     ; Offscreen shadow/water target scale: 1, 2, or 4
```

---

## 7. Troubleshooting

- **Configure says `SDL : NOT FOUND`:** Install `libsdl2-dev` (or `libsdl3-dev`), then re-run `cmake --preset linux-release && cmake --build --preset linux-release`.
- **Single-instance lock prevents second launch:** The engine holds a POSIX `flock` lock under `$XDG_RUNTIME_DIR` (fallback `/tmp`). Close the running instance before launching another.
- **Headless / custom OpenAL backend:** OpenAL Soft respects `ALSOFT_DRIVERS` (e.g. `ALSOFT_DRIVERS=pipewire`, `pulse`, `alsa`, or `null` for silent headless runs).
- **Include hygiene check for contributors:** Run `python3 scripts/check_includes.py --check` to ensure no backslash or case-mismatched `#include` directives were introduced.
