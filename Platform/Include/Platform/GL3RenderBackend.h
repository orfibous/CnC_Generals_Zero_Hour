// Command & Conquer Linux native port — OpenGL 3.3 Core Render Backend control API.
// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#ifndef CNC_PLATFORM_GL3RENDERBACKEND_H
#define CNC_PLATFORM_GL3RENDERBACKEND_H

#include "Platform/D3D8Compat.h"
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// Optional presentation hook (e.g., SDL_GL_SwapWindow) invoked by IDirect3DDevice8::Present.
typedef void (*GL3SwapBuffersCallback)(void* userData);

// Modern graphics & Phase-7 configuration knobs (4K/widescreen, MSAA, anisotropy, VSync).
typedef enum GL3DisplayMode {
    GL3_DISPLAY_BORDERLESS = 0,
    GL3_DISPLAY_EXCLUSIVE  = 1,
    GL3_DISPLAY_WINDOWED   = 2
} GL3DisplayMode;

typedef enum GL3VSyncMode {
    GL3_VSYNC_OFF      = 0,
    GL3_VSYNC_ON       = 1,
    GL3_VSYNC_ADAPTIVE = 2
} GL3VSyncMode;

typedef struct GL3BackendConfig {
    UINT maxAnisotropy;     // Clamped to hardware limit (default: 16)
    UINT msaaSamples;       // Requested MSAA sample count (default: 0)
    BOOL vsyncEnabled;      // Swap interval control (default: TRUE)
    BOOL allowNon4x3Modes;  // Enumerate widescreen & 4K modes (default: TRUE)
    BOOL enableDebugLogs;   // Verbose GL3 backend diagnostics (default: FALSE)
} GL3BackendConfig;

typedef struct GL3ModernConfig {
    UINT  maxAnisotropy;     // 1..16 (0 treated as 1; clamped to hardware limit)
    UINT  msaaSamples;       // 0, 2, 4, 8
    UINT  vsyncMode;         // GL3VSyncMode: 0=Off, 1=On, 2=Adaptive
    UINT  shadowTargetScale; // 1..4 (default: 2 on Linux)
    UINT  displayMode;       // GL3DisplayMode: 0=Borderless, 1=Exclusive, 2=Windowed
    UINT  monitorIndex;      // 0 = primary monitor
    float uiScale;           // 0.0f = Auto, or explicit scale (e.g. 1.0..2.0)
    BOOL  allowNon4x3Modes;  // TRUE = enumerate widescreen/ultrawide/4K modes
} GL3ModernConfig;

// Diagnostic runtime statistics.
typedef struct GL3BackendStats {
    uint64_t drawCalls;
    uint64_t trianglesSubmitted;
    uint64_t textureUploads;
    uint64_t bufferUploads;
    uint64_t renderTargetSwitches;
    uint64_t presentCount;
    BOOL     glContextActive;
} GL3BackendStats;

// Explicitly notify the backend whether an OpenGL 3.3+ context is current on this thread.
// By default (if never forced), the backend auto-detects via libepoxy (epoxy_gl_version() >= 33).
void GL3BackendSetContextActive(BOOL active);
void GL3BackendResetContextAutoDetect(void);
BOOL GL3BackendIsContextActive(void);

// Hook SDL2/SDL3 window buffer swap into IDirect3DDevice8::Present().
void GL3BackendSetSwapCallback(GL3SwapBuffersCallback callback, void* userData);

// Register the live desktop display mode so EnumAdapterModes / GetAdapterDisplayMode report it
// (including native 4K / ultrawide resolutions).
void GL3BackendRegisterDesktopMode(UINT width, UINT height, UINT refreshRate);

// Read/update modern renderer settings.
void GL3BackendSetConfig(const GL3BackendConfig* config);
void GL3BackendGetConfig(GL3BackendConfig* outConfig);
void GL3BackendSetModernConfig(const GL3ModernConfig* config);
void GL3BackendGetModernConfig(GL3ModernConfig* outConfig);

// Read/reset backend statistics.
void GL3BackendGetStats(GL3BackendStats* outStats);
void GL3BackendResetStats(void);

// Format utility helpers shared by the backend and tests.
UINT GL3FormatBytesPerPixel(D3DFORMAT format);
BOOL GL3FormatIsCompressed(D3DFORMAT format);
UINT GL3FormatRowPitch(D3DFORMAT format, UINT width);
UINT GL3FormatSurfaceSize(D3DFORMAT format, UINT width, UINT height);

#ifdef __cplusplus
} // extern "C"
#endif

#endif // CNC_PLATFORM_GL3RENDERBACKEND_H
