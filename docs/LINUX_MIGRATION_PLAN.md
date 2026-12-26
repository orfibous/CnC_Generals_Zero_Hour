# Linux Native Migration Plan — C&C: Generals & Zero Hour

This document defines the concrete engineering plan to make both **Command & Conquer: Generals – Zero Hour** (`GeneralsMD/`) and **Command & Conquer: Generals** (`Generals/`) compile and run **natively on Linux (x86_64)** using modern C++17, CMake + Ninja, and open-source Linux libraries.

---

## 1. Executive Summary & Scope

### Target Games & Shared Codebase Reality

The repository contains two full copies of the engine:

| Metric (`Code/` trees) | Count |
|---|---:|
| `GeneralsMD/Code` (Zero Hour v1.04) total files | 3,197 |
| `Generals/Code` (Generals v1.08) total files | 2,870 |
| Shared relative paths | 2,845 |
| Shared paths with **identical** code body (excluding GPL banner) | 1,910 |
| Shared paths with differing code | 935 |
| `GeneralsMD`-only files | 352 |
| `Generals`-only files | 25 |

**Dual-Game Strategy:**
1. Build new Linux platform abstractions (windowing, input, audio, video, filesystem, graphics backend, compatibility headers) in a shared or cleanly mirrored layout so both `GeneralsMD` and `Generals` reuse them.
2. Drive **Zero Hour (`GeneralsMD/`)** to full compilation and playable bring-up first (it is the superset codebase).
3. Propagate mechanical fixes (header casing, backslash includes, C++17 fixes, 64-bit fixes, shared `WWVegas` / `Compression` / `GameEngine` portability edits) to **`Generals/`** at each completed milestone, and verify both `CNC_BUILD_ZERO_HOUR=ON` and `CNC_BUILD_GENERALS=ON`.
4. Defer Windows MFC/3DSMax art tools (`WorldBuilder`, `GUIEdit`, `ParticleEditor`, `max2w3d`, `Launcher`, `Autorun`) until both game executables run natively.

### Core Runtime Compilation Footprint (`GeneralsMD/Code`, from `RTS.dsw`)

The game executable (`RTS`) links the following core modules (~990 `.cpp`/`.c` translation units, excluding `Tools/` and stripped SDKs):

| Module | `.dsp` Source Count | Required for Linux Runtime? |
|---|---:|---|
| `Main` (`RTS.dsp`) | 1 `.cpp` | Replace `WinMain.cpp` with POSIX/SDL `main.cpp` |
| `GameEngine` | 582 `.cpp` | **Yes** (core simulation, UI, INI, networking) |
| `GameEngineDevice` | 102 `.cpp` | **Yes** (`W3DDevice` + new `LinuxDevice` / OpenAL / FFmpeg) |
| `WWVegas/WW3D2` | 109 `.cpp` | **Yes** (scene graph + renderer; port DX8 backend) |
| `WWVegas/WWLib` | 80 `.cpp` | **Yes** (core utilities, containers, threading, files) |
| `WWVegas/WWMath` | 35 `.cpp` | **Yes** (vectors, matrices, collision, culling) |
| `WWVegas/wwshade` | 23 `.cpp` | **Yes** (shader framework; port DX8 shader paths) |
| `WWVegas/WWSaveLoad` | 12 `.cpp` | **Yes** (chunk/chunk-io serialization) |
| `WWVegas/WWDebug` | 3 `.cpp` | **Yes** (assertions, logging, memlog) |
| `WWVegas/Wwutil` | 2 `.cpp` | **Yes** (misc helpers) |
| `Compression` | 30 `.cpp/.c` | **Yes** (EAC codecs + system `ZLIB` + LZH replacement/guard) |
| `debug` / `profile` | 19 `.cpp` | Optional / stub in initial builds |
| `WWVegas/WWDownload` | 4 `.cpp` | Stub initially (legacy auto-patcher FTP) |
| `EABrowserDispatch` | IDL only | **Stub / remove** (IE ActiveX browser control) |
| `Benchmark` | Stub header | **Stub / remove** (BYTEmark stripped) |
| `WWVegas/WWAudio` & `WPAudio` | 38 `.cpp` | **Not linked by `RTS.dsw`** — game uses `MilesAudioDevice` directly |

---

## 2. Codebase Audit: Concrete Portability Blockers

Automated static analysis of `GeneralsMD/Code` (excluding `Tools/`) shows the exact surface area to port:

| Blocker Category | Hits | Files | Primary Hotspots |
|---|---:|---:|---|
| Case-mismatched `#include "..."` | 685 | 186 unique headers | `"vector.h"`→`"Vector.H"`, `"Common/File.h"`→`"Common/file.h"`, `"WW3D2/DX8Wrapper.h"`→`"WW3D2/dx8wrapper.h"`, `"rawfile.h"`→`"RAWFILE.H"` |
| Backslash `#include` (`\`) | 154 | 20 | `GameEngine` (144), `WPAudio` (4), `WWLib` (2) |
| `timeGetTime` / QPC Win32 timers | 367 | 72 | `GameEngine` (276), `W3DDevice` (40), `WWLib` (15) |
| MSVC keywords/types (`__int64`, `__forceinline`, `__cdecl`, etc.) | 228 | 69 | `GameEngine` (92), `WWLib` (57), `W3DDevice` (13), `WWDebug` (12) |
| GameSpy SDK references | 199 | 56 | `GameEngine/Source/GameNetwork/GameSpy/*` (100% isolated to `GameEngine`) |
| MSVC inline assembly (`__asm` / `_asm`) | 137 | 29 | `WWLib` (`lcw.cpp`, `rlerle.h`, `mutex.h`, `blitblit.h`, `cpudetect.cpp`, `mpu.cpp`), `WWMath` (`vp.cpp`, `wwmath.h`, `matrix3d.cpp`), `WWDebug`, `BaseType.h` |
| D3D8 shaders (`Create/SetVertexShader`, `PixelShader`, `D3DXAssembleShader`) | 64 | 12 | `W3DShaderManager.cpp` (21), `W3DWater.cpp` (17), `wwshade/shdhwshader.cpp` (10), `W3DVolumetricShadow.cpp` (5) |
| `#include <windows.h>` | 59 | 58 | `PreRTS.h` (pulled into all `GameEngine` TUs), `WWLib` (14), `WW3D2` (7), `Win32Device` (7), `W3DDevice` (6) |
| Win32 file I/O (`CreateFile`, `FindFirstFile`, etc.) | 56 | 30 | `GameEngine` (15), `WWLib` (13), `debug` (12), `WW3D2` (4) |
| Win32 threads & sync (`CRITICAL_SECTION`, `CreateThread`, `Interlocked*`) | 55 | 26 | `GameEngine` (16), `WWLib` (13), `WWDebug` (7) |
| Win32 Registry (`RegOpenKey*`, `RegQueryValue*`, etc.) | 46 | 5 | `WWLib/registry.cpp` (15), `WWDownload` (17), `GameEngine/Common/System/registry.cpp` (8), `urllaunch.cpp` (6) |
| `#include <d3d8.h>` / `<d3dx8.h>` | 44 | 40 | `WW3D2` (20), `W3DDevice` (13), `wwshade` (6), `GameEngine` (2), `WWLib` (2) |
| DirectInput / DirectSound / VfW / MMSYSTEM | 19 | 16 | `PreRTS.h`, `Win32Device`, `WW3D2`, `WWLib` |
| WinSock (`WSAStartup`, `SOCKET`, `ioctlsocket`, etc.) | 37 | 9 | `GameNetwork/{udp,Transport,IPEnumeration,DownloadManager}.cpp`, `WWDownload/FTP.CPP` |
| Windows GDI font rasterization (`CreateFont`, `GetGlyphOutline`, `CreateDIBSection`) | 6+ | 3 | `WW3D2/render2dsentence.cpp`, `WWLib/dib.cpp`, `WW3D2/texturethumbnail.cpp` |
| ATL / COM / OLE | 7 | 4 | `PreRTS.h`, `WOLBrowser/WebBrowser.cpp`, `WinMain.cpp` |
| SEH (`__try` / `__except` / `__finally`) | 5 | 3 | `WWLib/Except.cpp`, `Main/WinMain.cpp` |
| STLport / pre-standard headers (`<hash_map>`, `<fstream.h>`) | 6 | 4 | `PreRTS.h`, `STLTypedefs.h`, `WWLib` |
| Miles Sound System (`mss.h`) | 6 | 6 | `GameEngineDevice/Source/MilesAudioDevice/MilesAudioManager.cpp` (only 1 runtime file!) |
| Bink Video (`bink.h`) | 1 | 1 | `GameEngineDevice/Source/VideoDevice/Bink/BinkVideoPlayer.cpp` |
| SafeDisc DRM | 1 | 1 | `Main/WinMain.cpp` + `Common/CopyProtection.cpp` |

---

## 3. Target Linux Native Architecture & Library Replacements

| Subsystem | Legacy Win32 / Proprietary | Linux Native Replacement | Notes |
|---|---|---|---|
| **Build System** | VC6 `.dsw`/`.dsp` | **CMake + Ninja** (`CMakePresets.json`) | Already bootstrapped for GCC & Clang |
| **C++ Runtime & STL** | MSVC 6 CRT + STLport 4.5.3 | **C++17 STL** (`libstdc++` / `libc++`) | Replace `<hash_map>` with `<unordered_map>`, `<fstream.h>` with `<fstream>` |
| **Windowing, Events & Input** | Win32 `HWND`/`WndProc` + DirectInput 8 | **SDL2** or **SDL3** | Replaces `WinMain.cpp`, `Win32DIKeyboard`, `Win32DIMouse`, `Win32Mouse`, `Win32OSDisplay`, `W3DMouse` |
| **3D Graphics & Shaders** | Direct3D 8 + D3DX8 + `vs.1.1`/`ps.1.1` | **OpenGL 3.3 Core** (or **Vulkan** / **SDL_gpu**) via `WW3D2` backend | See Section 5 for architectural trade-offs |
| **2D Font Rasterization** | Windows GDI (`CreateFont`, `GetGlyphOutline`) | **FreeType 2 + Fontconfig** | Replaces glyph rasterization in `WW3D2/render2dsentence.cpp` |
| **Audio** | RAD Miles Sound System (`mss32.lib`) | **OpenAL Soft** + **FFmpeg / dr_mp3 / dr_wav** | Single backend class replacing `MilesAudioManager` |
| **Video Playback** | RAD Bink (`binkw32.lib`) | **FFmpeg** (`libavformat`/`libavcodec`/`libswresample`) | FFmpeg natively decodes `.bik` video/audio; stub first for bring-up |
| **Compression** | EAC + ZLib 1.1.4 + LZH-Light | **EAC** (ported) + **system `ZLIB::ZLIB`** + open-source LZH/guard | EAC already compiles on Linux x86_64 |
| **Filesystem & `.BIG` Archives** | Win32 `CreateFile`/`FindFirstFile` | **POSIX / `std::filesystem`** with case-insensitive path resolver | Must normalize `\` → `/` and perform case-insensitive lookups for loose files & `.big` entries |
| **Registry / Config** | Windows Registry (`HKLM/HKCU`) | **XDG INI config** (`~/.config/CnCGeneralsZeroHour/registry.ini`) | Replaces the 5 `registry.cpp` / registry helper call sites |
| **Threading, Sync & Timing** | `CRITICAL_SECTION`, `CreateThread`, `timeGetTime`, QPC | **`std::mutex` / `std::recursive_mutex`**, **`std::thread`**, **`std::chrono::steady_clock`** | Preserve millisecond wrap/monotonicity semantics expected by `GameLogic` |
| **Networking (LAN)** | WinSock 1/2 (`wsock32.lib`) | **POSIX BSD sockets** (`<sys/socket.h>`, `<arpa/inet.h>`, `getifaddrs`) | Keeps LAN multiplayer working natively |
| **Networking (Online / Browser)** | GameSpy SDK + `EABrowserDispatch` + `WOLBrowser` | **Compile-time stub (`CNC_ENABLE_GAMESPY=OFF`)** | Can later plug in community backends (e.g., GenOnline/Revora-compatible protocol) |
| **DRM / Copy Protection** | SafeDisc (`CdaPfn.h`, `CopyProtection`) | **No-op stub** | Required since SafeDisc is Windows-only and stripped |
| **Crash Handling / Stack Traces** | Win32 SEH + `imagehlp.h` | **POSIX signals + `execinfo.h` / `libunwind`** | Replaces `StackDump.cpp` and `Except.cpp` |

---

## 4. Phased Implementation Plan

Each phase ends with a verifiable CMake build gate on both `linux-debug` (GCC) and `linux-clang-debug` (Clang).

### Phase 0 — Project Bootstrap *(Completed)*
- [x] Clone fork, add `upstream` remote, create `linux-native-migration` branch.
- [x] Create root `CMakeLists.txt`, `CMakePresets.json`, `cmake/PlatformLinux.cmake`, `.gitignore`, and `AGENTS.md`.
- [x] Compile `zh_compression_eac` and `gen_compression_eac` cleanly on Linux x86_64 (GCC 15 & Clang 21) with 64-bit fixes in `EAC/huffencode.cpp` and `EAC/gimex.h`.

### Phase 1 — Header Hygiene, Platform Compatibility Layer & `Compression`
**Goal:** Eliminate mechanical filesystem/compiler blockers and compile the complete `Compression` library on Linux.

1. **Automated `#include` Normalization (both `GeneralsMD` and `Generals`):**
   - Convert all 154 `#include` directives containing backslashes (`\`) to forward slashes (`/`).
   - Fix all 685 case-mismatched `#include "..."` directives across the 186 mismatched headers (prefer matching exact on-disk casing rather than renaming files so diffs against `upstream` remain readable).
   - Add a CI/script check to prevent new backslash or case-mismatched includes.
2. **Core Compatibility & Type Layer (`Platform/` or `Libraries/Include/Lib/`):**
   - Port `BaseType.h`:
     - Guard MSVC `#pragma warning(...)` with `#ifdef _MSC_VER`.
     - Map `Int64` / `UnsignedInt64` to `int64_t` / `uint64_t` (and verify `Int`/`UnsignedInt` stay strictly 32-bit `int32_t`/`uint32_t`).
     - Replace MSVC `__forceinline` macro with `inline __attribute__((always_inline))` on GCC/Clang.
     - Replace `__asm` in `fast_float2long_round`, `fast_float_trunc`, `fast_float_floor`, `fast_float_ceil` with deterministic portable C++ / `<cmath>` / `std::memcpy` bit-manipulation equivalents and add unit tests verifying exact rounding behavior against expected edge cases.
     - Avoid polluting global namespace with `#define min`/`#define max` macros that clash with `<algorithm>`.
   - Create a small Linux platform compatibility header (e.g. `cmake`/include `Platform/PlatformCompat.h`) providing clean cross-platform abstractions for:
     - Calling conventions (`__cdecl`, `__stdcall`, `__fastcall` → empty on Linux).
     - String helpers (`stricmp`→`strcasecmp`, `strnicmp`→`strncasecmp`, `_snprintf`→`snprintf`, `_vsnprintf`→`vsnprintf`, `_strdup`→`strdup`, `itoa`/`_itoa`).
     - Monotonic millisecond & high-resolution timers (`PlatformGetTimeMs()`, `PlatformGetPerfCounter()`).
     - Explicit fixed-width integer aliases where Win32 types (`DWORD`, `WORD`, `BYTE`, `LONG`, `ULONG`, `BOOL`, `UINT`, `HANDLE`) appear in shared headers—ensuring `DWORD`/`LONG` are **32-bit** (`uint32_t`/`int32_t`), NOT 64-bit `long`.
   - Port `GameEngine/Include/Common/STLTypedefs.h` & `PreRTS.h`:
     - Replace `<hash_map>` with `<unordered_map>` and adapt `rts::hash` / `std::hash` functors.
     - Remove unconditional Windows-only headers (`<atlbase.h>`, `<windows.h>`, `<direct.h>`, `<EXCPT.H>`, `<imagehlp.h>`, `<io.h>`, `<mmsystem.h>`, `<objbase.h>`, `<ocidl.h>`, `<shellapi.h>`, `<shlobj.h>`, `<snmp.h>`, `<TCHAR.H>`, `<vfw.h>`, `<wininet.h>`, `<winreg.h>`, `<dinput.h>`) behind `#ifdef _WIN32`.
     - Replace `<fstream.h>` with `<fstream>`.
3. **Complete `Compression` Library (`zh_compression`, `gen_compression`):**
   - Link system `ZLIB::ZLIB` (replacing stripped `Libraries/Source/Compression/ZLib`).
   - Audit `Compression/LZHCompress/NoxCompress.cpp`: either wire an open-source LZH implementation or disable `COMPRESSION_NOXLZH` cleanly if Zero Hour `.big`/`.map`/`.sav` assets only use RefPack/ZLib (verify against `CompressionManager.cpp` first).
   - Add a CTest round-trip test for RefPack, Huffman, BTree, and ZLib compression/decompression.

**Exit Gate:** `zh_compression` and `gen_compression` compile cleanly and pass CTest round-trip tests on GCC & Clang.

---

### Phase 2 — Core `WWVegas` Foundation (`WWDebug`, `WWLib`, `WWMath`, `WWSaveLoad`, `Wwutil`)
**Goal:** Compile Westwood's foundational non-graphics libraries cleanly on Linux x86_64.

1. **`WWDebug` (3 `.cpp`):**
   - Replace Win32 debug output (`OutputDebugString` → `stderr`/log), `CRITICAL_SECTION` → `std::recursive_mutex`, and inline `__asm` stack/debug breaks (`__builtin_trap()` / `raise(SIGTRAP)`).
2. **`WWMath` (35 `.cpp`):**
   - Replace x86 `__asm` in `wwmath.h`, `vp.cpp` (VectorProcessor), and `matrix3d.cpp` with portable C++ (and optional SSE2 intrinsics via `<immintrin.h>`).
   - Guard/verify FPU control-word helpers (`Fast_To_Int_Truncate`, `Fast_To_Int_Floor`, etc.).
   - Add unit tests for matrix multiplication, quaternions, `VectorProcessor`, and AABB/OBB intersection.
3. **`WWLib` (80 `.cpp`):**
   - **Memory (`always.h`):** Reconcile custom `operator new`/`delete` and `W3DMPO` memory pool glue with C++17 (sized `delete`, `noexcept`, alignment) without breaking third-party Linux shared libraries.
   - **Concurrency (`mutex.h`, `thread.cpp`, `critsection.h`):** Replace Win32 `CRITICAL_SECTION`, `CreateThread`, `WaitForSingleObject`, and `__asm` atomics with `std::mutex`, `std::thread`, `std::condition_variable`, and `std::atomic`.
   - **Inline assembly:** Replace `__asm` in `lcw.cpp`, `rlerle.h`, `blitblit.h`, `mpu.cpp`, `cpudetect.cpp` (`<cpuid.h>`).
   - **File I/O (`rawfile.cpp`, `bufffile.cpp`, `ffactory.cpp`):** Replace Win32 `CreateFile`/`ReadFile`/`WriteFile` with POSIX `open`/`read`/`write` or `FILE*`, with `/` path normalization and case-insensitive fallback.
   - **Registry (`registry.cpp`):** Implement INI-backed registry store under XDG config path.
   - **Skip/exclude Windows-only obsolete files** from Linux CMake target: `ddraw.cpp`, `dib.cpp`, `Except.cpp` (replace with POSIX signal/backtrace), `wwmouse.cpp` (DirectInput/Win32 cursor), `win.cpp`, `launch.cpp`, `realcrc.cpp` (keep portable parts).
4. **`WWSaveLoad` (12 `.cpp`) & `Wwutil` (2 `.cpp`):**
   - Audit chunk headers (`ChunkLoadClass` / `ChunkSaveClass`) for strict 32-bit struct sizes (`uint32_t` instead of `unsigned long`) so `.w3d` and save files parse identically on LP64.
   - Replace Win32 file/time calls in `Wwutil`.

**Exit Gate:** `zh_wwdebug`, `zh_wwmath`, `zh_wwlib`, `zh_wwsaveload`, `zh_wwutil` compile and link cleanly on GCC & Clang with passing unit tests.

---

### Phase 3 — Headless `GameEngine` (`Common`, `GameLogic`, `GameNetwork`, `GameClient`)
**Goal:** Compile the entire 582-file `GameEngine` static library on Linux (without Win32 or GameSpy).

1. **Legacy C++98 → C++17 Fixes across `GameEngine`:**
   - Fix VC6 `for (Int i = ...)` loop-variable scope leaks, missing `typename` in templates, narrowing conversions, `const char*` string literal assignments, non-standard friend declarations, and 64-bit pointer-to-integer casts (`Int`/`UnsignedInt` storing pointers → `intptr_t` or typed handles).
2. **`Common/` (132 files):**
   - **Time:** Replace `timeGetTime()` / `GetTickCount()` / `QueryPerformanceCounter()` (276 hits across `GameEngine`) with the unified monotonic platform clock.
   - **Memory (`GameMemory.cpp`):** Verify 64-bit alignment (8/16-byte alignment for `MemoryPool` / `DynamicMemoryAllocator` blocks; on Win32 blocks were 4-byte aligned, which will crash SSE instructions on x86_64!).
   - **Threading (`CriticalSection.h`):** Replace `CRITICAL_SECTION` with `std::recursive_mutex`.
   - **Registry (`Common/System/registry.cpp`):** Hook into the XDG INI registry implementation (stores game language, install paths, user data dir, options).
   - **User Data Directory:** Map `My Documents\Command and Conquer Generals Zero Hour Data\` to `$XDG_DATA_HOME/CnCGeneralsZeroHour/` (default `~/.local/share/CnCGeneralsZeroHour/`).
   - **CopyProtection / SafeDisc (`CopyProtection.cpp`):** No-op / always-valid stub.
   - **StackDump (`StackDump.cpp`):** Replace `imagehlp.h` / `StackWalk` with `backtrace()` + `dladdr()` / `abi::__cxa_demangle()`.
   - **Unicode / `WideChar`:** Audit `UnicodeString` — on Windows `wchar_t` is **16-bit (UTF-16)**, while on Linux `wchar_t` is **32-bit (UTF-32)**!
     - **CRITICAL:** `.csf` localized string files (`GameText.cpp`) store **UTF-16LE** strings on disk! Either define `WideChar` as `char16_t` (with UTF-16 helpers) OR convert UTF-16LE ↔ `wchar_t` explicitly at `.csf` / `.sav` / network serialization boundaries. Choosing explicit conversion at I/O boundaries vs `char16_t` should be decided upfront at the start of Phase 3 (recommended: `char16_t` or explicit `uint16_t` wire/file decoding in `GameText.cpp` + `UnicodeString` helpers so `wcs*` or custom UTF-16 functions are completely consistent).
   - **Save/Replay/INI Binary Compatibility:** Audit `Xfer` (`XferSave`, `XferLoad`, `XferCRC`) so serialized types match exact byte widths.
3. **`GameLogic/` (259 files):**
   - Largely platform-independent once `PreRTS.h`, `BaseType.h`, timers, and C++17 syntax are resolved.
   - Audit any `DWORD`/`LONG` or pointer-size assumptions in `Object`, `PartitionManager`, `Pathfinder`, `ScriptEngine`, and `TerrainLogic`.
   - Verify deterministic CRC calculation (`LogicRandomValue`, `GameLogic::getCRC`).
4. **`GameClient/` (147 files):**
   - Replace Win32 `MessageBox` calls (used in fatal error dialogs / GUI callbacks) with SDL message boxes or console logging.
   - Replace Windows IME (`IMEManager.cpp`, `ImmGet*`) with an SDL text-input (`SDL_StartTextInput` / `SDL_TEXTINPUT` / `SDL_TEXTEDITING`) implementation or initial stub.
   - Ensure `AsciiString` / `FileSystem` path handling works with `/` and case-insensitive asset lookups.
5. **`GameNetwork/` (47 files):**
   - Gate all **GameSpy** files (`GameSpy/*`, `GameSpyChat.cpp`, `GameSpyGP.cpp`, `GameSpyGameInfo.cpp`, `GameSpyOverlay.cpp`) behind `CNC_ENABLE_GAMESPY` (default `OFF`) and provide clean stub interfaces so menus and skirmish/LAN link cleanly.
   - Stub `WOLBrowser/WebBrowser.cpp` (COM/IE embedded browser).
   - Port **LAN / UDP networking** (`udp.cpp`, `Transport.cpp`, `IPEnumeration.cpp`, `FirewallHelper.cpp`, `NetworkUtil.cpp`):
     - Replace WinSock initialization (`WSAStartup`/`WSACleanup`), `closesocket`→`close`, `ioctlsocket(FIONBIO)`→`fcntl(O_NONBLOCK)`, `WSAGetLastError()`→`errno`, and `gethostbyname`/interface enumeration with POSIX `getifaddrs()`.

**Exit Gate:** `zh_gameengine` compiles cleanly into `libzh_gameengine.a` on GCC & Clang.

---

### Phase 4 — Platform Devices (`LinuxDevice`, Audio, Video, Entry Point)
**Goal:** Implement concrete Linux replacements for everything under `GameEngineDevice/Win32Device/`, `MilesAudioDevice/`, `VideoDevice/`, and `Main/WinMain.cpp`.

*(Prerequisite: install `libsdl2-dev` or `libsdl3-dev` on the development machine.)*

1. **Application Entry Point (`Main/LinuxMain.cpp`):**
   - Standard `int main(int argc, char *argv[])` calling `GameMain(argc, argv)`.
   - Single-instance lock via POSIX file lock (`flock` in `$XDG_RUNTIME_DIR` or `/tmp`) replacing Win32 `CreateMutex(GENERALS_GUID)`.
   - Command-line flags (`-win`, `-xres`, `-yres`, `-quickstart`, `-noshellmap`, `-mod`, etc.) preserved verbatim.
   - SDL window creation & event pump replacing `WndProc` and `serviceWindowsOS()`.
2. **`LinuxDevice` (mirroring `GameEngineDevice/*/Win32Device/`):**
   - `LinuxGameEngine` (`CreateGameEngine()` factory wiring Linux filesystem, SDL input, OpenAL audio, FFmpeg video, W3D client/logic).
   - `LinuxLocalFileSystem` & `LinuxLocalFile` (POSIX I/O + **case-insensitive path resolution** cache for `Data/`, `Maps/`, `INI/`, etc., plus backslash-to-slash normalization).
   - `LinuxBIGFileSystem` & `LinuxBIGFile` (reads EA `.big` archives using POSIX I/O and case-insensitive entry lookup; verify big-endian header integers with explicit `uint32_t` byte swaps).
   - `LinuxCDManager` (no-op / always-present stub — Steam/EA installations have all `.big` files on disk).
   - `SDLKeyboard` & `SDLMouse` (implementing `Keyboard` and `Mouse` interfaces, mapping SDL keycodes/scancodes to `KEY_*` constants in `KeyDefs.h`, handling cursor capture/clipping, hardware/software cursor, mouse wheel, and double-clicks).
3. **Audio (`OpenALAudioDevice` replacing `MilesAudioDevice`):**
   - Implement `OpenALAudioManager : public AudioManager` (replacing the single file `MilesAudioManager.cpp`):
     - Context/device management via **OpenAL Soft**.
     - 2D UI sounds, streaming music tracks (`.mp3`/`.wav` from `.big` archives), 3D positional world sounds with listener orientation & distance rolloff, speech/voice channels, volume sliders, pause/resume.
     - Audio decoding from in-memory / `.big` streams using **FFmpeg** (`libavformat`/`libavcodec`/`libswresample` custom `AVIOContext`) or lightweight `dr_wav` + `dr_mp3`.
4. **Video (`FFmpegVideoDevice` replacing `VideoDevice/Bink`):**
   - Implement `FFmpegVideoPlayer : public VideoPlayer` (replacing `BinkVideoPlayer.cpp`):
     - Step 4a: Start with a clean `NullVideoPlayer` stub (immediately completes playback so boot/logos/menus don't block).
     - Step 4b: Implement real `.bik` decoding via FFmpeg (`libavformat`/`libavcodec`/`libswscale`/`libswresample`) uploading frames to a dynamic texture and routing audio to OpenAL.

**Exit Gate:** All non-renderer device libraries compile cleanly; unit/smoke tests can mount real `.big` archives, parse `Data/INI/*.ini`, and play audio through OpenAL on Linux.

---

### Phase 5 — Graphics & Renderer Port (`WW3D2`, `wwshade`, `W3DDevice`)
**Goal:** Replace Direct3D 8 + D3DX8 + GDI fonts with a Linux-native GPU backend.

This is the largest architectural subsystem in the port (~109 `.cpp` in `WW3D2`, 23 in `wwshade`, ~100 in `W3DDevice`).

#### Architectural Decision for the D3D8 Backend
Two viable paths exist — choose before coding Phase 5:

- **Option A — Native OpenGL 3.3 Core Backend inside `WW3D2` *(Recommended first target)*:**
  - Replace the D3D8 calls inside `dx8wrapper.cpp`, `dx8vertexbuffer.cpp`, `dx8indexbuffer.cpp`, `dx8texman.cpp`, `dx8caps.cpp`, `dx8fvf.cpp`, `texture.cpp`, `surfaceclass.cpp`, and `render2dsentence.cpp` with an internal `RenderBackend` / GL3 implementation (using `GLAD`/`libepoxy` + SDL GL context).
  - Translate DX8 fixed-function state (matrices, lighting, fog, alpha test, texture stage states `TSS_*`, blend modes, stencil) into a clean **ubershader / specialized GLSL shader set**.
  - Translate the ~12 custom DX8 shader effects (`W3DShaderManager.cpp`, `W3DWater.cpp`, `W3DVolumetricShadow.cpp`, `W3DProjectedShadow.cpp`, `HeightMap.cpp`, `W3DSnow.cpp`, `W3DSmudge.cpp`, `W3DTreeBuffer.cpp`, `wwshade`) into **GLSL 330** shaders.
  - Replace `D3DX*` helpers (matrix math, DDS/TGA/BMP texture loading, mipmap generation) with `WWMath` + lightweight DDS/image loaders (`stb_image` / custom DDS DXT1/DXT3/DXT5 parser, which OpenGL supports natively via `GL_EXT_texture_compression_s3tc`).
  - *Pros:* Broadest Linux hardware/VM compatibility, straightforward debugging with RenderDoc, modest code complexity, matches existing `WW3D2` immediate-style state machine well.

- **Option B — Vulkan / SDL_gpu Backend:**
  - Higher initial boilerplate (pipeline state object caching for every fixed-function render-state combination, descriptor sets, command buffers, synchronization), though great long-term performance. Can be added later once `WW3D2`'s D3D8 calls are cleanly abstracted behind an RHI interface.

#### Concrete Phase 5 Sub-Tasks
1. **Decouple Direct3D 8 types from public `WW3D2` / `W3DDevice` headers:**
   - Replace `IDirect3D8`, `IDirect3DDevice8`, `IDirect3DTexture8`, `IDirect3DVertexBuffer8`, `IDirect3DIndexBuffer8`, `D3DMATRIX`, `D3DPRESENT_PARAMETERS`, `D3DFORMAT`, `D3DCAPS8` with platform-neutral wrapper types (`RenderTexture*`, `RenderVertexBuffer*`, `RenderIndexBuffer*`, `WW3DFormat`, etc.).
2. **Texture Loading & Compression:**
   - Implement native `.dds` (DXT1/DXT3/DXT5/A8R8G8B8/R5G6B5), `.tga`, and `.bmp` texture loading + mipmap generation (replacing `D3DXCreateTextureFromFileInMemoryEx` / `D3DXLoadSurfaceFromSurface`).
3. **Font Rendering (`WW3D2/render2dsentence.cpp`):**
   - Replace Windows GDI (`CreateFont`, `GetGlyphOutline`, `CreateDIBSection`) with **FreeType 2 + Fontconfig** rasterizing glyphs directly into atlas textures.
4. **Core 2D & 3D Rendering Bring-Up Order:**
   1. Window clear + 2D UI quads (`Render2DClass`) + FreeType text (`Render2DSentenceClass`) → **Main Menu renders**.
   2. Heightmap terrain (`HeightMap.cpp`, `BaseHeightMapRenderObj.cpp`) + basic W3D meshes (`MeshClass`, `DX8PolygonRendererClass`).
   3. Textures, lighting, vertex colors, alpha blending/testing, fog, shroud/fog-of-war.
   4. Water (`W3DWater.cpp`), shadows (`W3DVolumetricShadow.cpp`, `W3DProjectedShadow.cpp`), decals, roads, bridges, trees (`W3DTreeBuffer.cpp`), particles, lasers, smudges, snow.
   5. Post-effects / shader passes (`W3DShaderManager.cpp`, `wwshade`).
5. **Disable `dx8webbrowser.cpp`:** Stub out (legacy embedded IE overlay).

**Exit Gate:** Full `zh_rts` executable links on Linux x86_64 and renders the Zero Hour main menu and a skirmish match.

---

### Phase 6 — Runtime Bring-Up, Gameplay Verification & Base `Generals/` Parity
**Goal:** Achieve stable, playable Linux native builds for **both** Zero Hour and base Generals.

1. **Zero Hour (`GeneralsMD`) Bring-Up with Real Game Assets:**
   - Place user-owned Steam/EA Zero Hour `.big` and `Data/` files in `GeneralsMD/Run/`.
   - Boot with `-win -quickstart -noshellmap` first, then full shell map and fullscreen.
   - Verify:
     - `.big` mounting, INI parsing, `.csf` localization (no garbled Unicode text).
     - Main menu, options persistence (XDG config), keyboard/mouse scrolling, box selection, hotkeys.
     - Skirmish match (USA, China, GLA + Generals Challenge), AI, pathfinding, superweapons, fog of war, minimap/radar.
     - Audio (music, SFX, 3D positional sound, unit voice responses) and Bink videos (intro, briefings, portraits).
     - Save/load game and replay playback.
     - LAN lobby & multiplayer match between two Linux instances (and verify CRC sync).
   - Run under **AddressSanitizer (`ASan`)** & **UndefinedBehaviorSanitizer (`UBSan`)** presets to catch 64-bit alignment, uninitialized memory, and UB bugs inherited from VC6.
2. **Base Generals (`Generals/`) Parity:**
   - Enable `CNC_BUILD_GENERALS=ON` across all phases/targets (`gen_ww*`, `gen_gameengine`, `gen_gameenginedevice`, `gen_rts`).
   - Reconcile the ~935 differing files between `Generals/` and `GeneralsMD/` where platform fixes are needed.
   - Verify base Generals boots and runs skirmish/campaign with Steam/EA Generals assets in `Generals/Run/`.

---

### Phase 7 — Native 4K / Widescreen Support & Modern Graphics Settings *(Faithful Enhancement)*
**Goal:** Deliver crisp 4K (`3840x2160`) and modern display/graphics support **without altering original gameplay, art direction, unit/map visuals, or deterministic multiplayer/replay compatibility**.

#### 7.1 4K, Widescreen & High-DPI Support
Audit of the current engine revealed five specific legacy assumptions that break or degrade 4K / 16:9 / ultrawide play:

1. **Remove Hardcoded 4:3 Resolution Lock (`W3DDisplay.cpp` & `OptionsMenu.cpp`):**
   - `W3DDisplay::getDisplayModeCount()` and `getDisplayModeDescription()` (`W3DDisplay.cpp:475-541`) explicitly filter out every mode failing `IS_FOUR_BY_THREE_ASPECT()` (`1.332 < w/h < 1.334`).
   - Replace this filter with all valid desktop/GPU display modes ≥ `800x600` (including `1920x1080`, `2560x1440`, `3840x2160`, `16:10`, and `21:9`), while handling Wayland/X11 HiDPI backing-pixel scaling cleanly via SDL (`SDL_WINDOW_ALLOW_HIGHDPI` / `SDL_GetWindowSizeInPixels`).
   - Remove legacy 800×600 QuickMatch resolution locks (`WOLWelcomeMenu.cpp:837`).
2. **Proper Hor+ Widescreen Camera & Viewport Aspect (`W3DView.cpp`):**
   - Currently `W3DView.cpp` keeps horizontal FOV fixed at `50°` (`m_FOV = 50.0f * PI/180.0f`), which causes **Vert-** cropping (overly zoomed-in view) on 16:9 / 4K / ultrawide monitors.
   - Update camera projection (`Set_View_Plane` / `Set_Aspect_Ratio`) to preserve the original 4:3 **vertical FOV (Hor+ scaling)** so widescreen/4K displays show natural proportions without altering `m_maxCameraHeight` gameplay constraints.
   - Fix the hardcoded 4:3 normalized viewport bounds `Vector2(-1, -0.75f)` / `Vector2(+1, +0.75f)` (`W3DView.cpp:658-659`) and the integer division `getWidth() / getHeight()` (`W3DView.cpp:1820`) used during camera scrolling.
3. **4K-Ready Font Scaling & High-DPI Glyph Atlases (`GlobalLanguage.cpp` & `render2dsentence.cpp`):**
   - `GlobalLanguage::adjustFontSize()` (`GlobalLanguage.cpp:192-200`) computes `m_xResolution / 800.0f` and **clamps it to `2.0f`**, causing unreadable, tiny text at 4K (`3840x2160` is 3.6× vertical / 4.8× horizontal over 800×600) and distorted sizing on ultrawide.
   - Scale fonts using vertical resolution (`m_yResolution / 600.0f`, configurable UI scale factor) and raise the clamp to support 4K/5K cleanly.
   - Expand `Render2DSentenceClass` (`WW3D2/render2dsentence.cpp`) FreeType glyph atlas texture pages (e.g., from legacy 256×256/512×512 up to 1024×1024/2048×2048) so crisp 4K glyphs do not evict and thrash each frame.
4. **Aspect-Preserving UI / HUD & Cursor Scaling (`GameWindowManager`, `ControlBar`, `W3DMouse`):**
   - Original `.wnd` layouts target `800x600` and stretch horizontally across the full screen on 16:9/4K.
   - Preserve exact 4:3 proportions for centered menus/dialogs over full-resolution 3D shellmaps/backgrounds, and anchor/scale the in-game bottom `ControlBar`, radar/minimap, and side HUD panels cleanly by vertical DPI scale without horizontal stretching.
   - Scale mouse cursor graphics cleanly with display DPI/resolution so cursors remain clearly visible at 4K.
5. **High-Resolution Render Targets (`W3DProjectedShadow`, `W3DWater`, `W3DShaderManager`):**
   - Allow internal offscreen render targets (projected shadows, water reflections/refraction, smudge/heat-haze buffers) to scale cleanly with display resolution instead of staying locked to low 2003 fixed dimensions that look visibly pixelated at 4K.

#### 7.2 Modern Graphics Settings *(Zero Gameplay / Art-Direction Alteration)*
All original graphics options in `Options.ini` and `GameLOD.cpp` (`UseShadowVolumes`, `UseShadowDecals`, `UseCloudMap`, `UseLightMap`, `ShowSoftWaterEdge`, `UseHeatEffects`, `UseTreeSway`, `UseEmissiveNightMaterials`, `MaxParticleCount`, `BuildingOcclusion`, `DynamicLOD`, `TextureReductionFactor`) remain 100% preserved. Add modern, opt-in display & rendering quality controls persisted cleanly in `Options.ini` (and exposed in `OptionsMenu.cpp` where appropriate):

| Setting | Options | Why It Matters (Faithful to Original Game) |
|---|---|---|
| **Display Mode** | Borderless Fullscreen (default), Exclusive Fullscreen, Windowed | Seamless Wayland/X11 support, instant Alt-Tab, no desktop mode-switching flicker |
| **Monitor Selection** | Primary / Display 1..N | Multi-monitor Linux desktop support via SDL |
| **UI Scale** | Auto (DPI-aware), 100%, 125%, 150%, 200% | Sharp, comfortable HUD/text on 1440p, 4K, and ultrawide screens |
| **Anti-Aliasing (MSAA)** | Off, 2×, 4×, 8× | Wires directly into the existing `m_antiAliasBoxValue` / `AntiAliasing` config slot (`GlobalData.cpp:910`) using hardware multisampling |
| **Anisotropic Filtering** | Off, 2×, 4×, 8×, 16× | Eliminates blurry ground/road/unit textures at oblique RTS camera angles at 4K without modifying original textures |
| **VSync / Presentation** | Off, On, Adaptive (Tear-Control) | Eliminates screen tearing on modern displays |
| **Render Frame Pacing** | Original 30 FPS lock / Native Refresh *(keep `GameLogic` strictly deterministic at 30 Hz)* | Smooth camera & UI frame pacing only if cleanly decoupled from `GameLogic`; **never** alter deterministic 30 Hz simulation ticks or replay/MP CRC sync |
| **Shadow / Effect Target Scale** | Original (1×), High (2×), Ultra (4×) | Crisp projected shadows and water reflections at 4K using the exact original rendering algorithms |
| **Modern Hardware LOD Detection** | Auto-detect modern OpenGL/Vulkan GPUs as `High` (`GameLOD.cpp`) | Fixes legacy `CPUNames`/`VideoNames` (`P3/P4/K7`, `V2..R300`) misclassifying modern GPUs as low-end and forcing `TextureReductionFactor` downscaling |
| **Texture Filtering** | Trilinear + full-resolution original mipmaps (`TextureReductionFactor = 0`) | Prevents unnecessary texture downsampling while keeping original `.dds`/`.tga` assets untouched |

**Fidelity Guardrails:**
- Do **not** alter unit models, shaders' artistic look, lighting colors, fog-of-war visibility, or camera height gameplay limits by default.
- Keep `GameLogic` tick rate, RNG, and network/replay binary formats strictly identical so replays and multiplayer CRC checks remain 100% compatible.
- Store any new `Options.ini` keys with safe defaults so existing user `Options.ini` files continue to load without breakage.

---

## 5. Major Risks & Mitigation

| Risk | Impact | Mitigation |
|---|---|---|
| **64-bit LP64 struct layout & pointer truncation** | Crashes, corrupt `.w3d`/`.map`/`.sav` loads, broken network packets | Enforce explicit `int32_t`/`uint32_t` in binary/wire formats, `static_assert(sizeof(...))` on critical structs, and enable `-Wpointer-to-int-cast -Wint-to-pointer-cast` + ASan/UBSan. |
| **`wchar_t` size mismatch (16-bit Win32 vs 32-bit Linux)** | Garbled UI text, broken `.csf` parsing, corrupt saves/replays | Decide Unicode strategy at start of Phase 3 (`char16_t` vs explicit UTF-16LE conversion at I/O boundaries) and test `.csf` loading immediately. |
| **Custom `operator new` / `MemoryPool` alignment on x86_64** | `SIGSEGV` on aligned SSE/AVX instructions or crashes in SDL/OpenAL/Mesa | Ensure pool allocations are at least `alignof(std::max_align_t)` (16 bytes) and isolate `GameMemory` pools from third-party shared libraries. |
| **Multiplayer / Replay CRC Desync** | Desyncs when replacing x87 FPU `__asm` or `STLport` hash ordering | Keep deterministic ordering in `GameLogic` containers (avoid iterating `std::unordered_map` where simulation order matters) and validate float rounding helpers with tests. |
| **Case-sensitive Linux filesystem** | Missing textures, INI files, maps, or mods failing to load | Normalize all separators `\`→`/` and implement a case-insensitive lookup cache in `LinuxLocalFileSystem` and `LinuxBIGFileSystem`. |
| **Dual-tree maintenance (`Generals` vs `GeneralsMD`)** | Fixing the same portability bug twice | Keep new Linux device/renderer/platform code shared where possible, and apply scripted/mechanical fixes to both trees together. |

---

## 6. Recommended Development Workflow & Next Action

1. **Install SDL development headers** before Phase 4:
   ```bash
   sudo apt install libsdl2-dev
   # or libsdl3-dev if targeting SDL3
   ```
2. **Execute one phase per focused PR/milestone** on `linux-native-migration` (or short-lived sub-branches merged into `linux-native-migration`), keeping both `linux-debug` (GCC) and `linux-clang-debug` (Clang) green after every change.
3. **Immediate Next Step (Phase 1):**
   - Run automated backslash and header-casing normalization across `GeneralsMD/Code` and `Generals/Code`.
   - Port `BaseType.h`, `STLTypedefs.h`, `PreRTS.h`, and add `Platform/PlatformCompat.h`.
   - Build and test the full `Compression` library (`zh_compression` & `gen_compression`) using EAC + system `ZLIB`.
