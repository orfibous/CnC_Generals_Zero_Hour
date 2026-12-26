// Command & Conquer Linux native port — OpenGL 3.3 Core Render Backend & D3D8/D3DX8 implementation.
// SPDX-License-Identifier: GPL-3.0-only

#include "Platform/GL3RenderBackend.h"

#include <epoxy/gl.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

namespace {

// =============================================================================
// Global Backend State & Configuration
// =============================================================================

std::mutex g_backendMutex;
int g_contextOverride = -1; // -1 = auto-detect via libepoxy, 0 = forced off, 1 = forced on
GL3SwapBuffersCallback g_swapCallback = nullptr;
void* g_swapUserData = nullptr;

GL3BackendConfig g_config = {
    16,    // maxAnisotropy
    0,     // msaaSamples
    TRUE,  // vsyncEnabled
    TRUE,  // allowNon4x3Modes
    FALSE  // enableDebugLogs
};

GL3ModernConfig g_modernConfig = {
    16,                     // maxAnisotropy
    0,                      // msaaSamples
    GL3_VSYNC_ON,           // vsyncMode
    2,                      // shadowTargetScale
    GL3_DISPLAY_BORDERLESS, // displayMode
    0,                      // monitorIndex
    0.0f,                   // uiScale (0 = Auto)
    TRUE                    // allowNon4x3Modes
};

UINT SanitizeMSAASamples(UINT samples) {
    if (samples <= 1u) return 0u;
    if (samples <= 2u) return 2u;
    if (samples <= 4u) return 4u;
    return 8u;
}

D3DDISPLAYMODE g_desktopMode = {1920, 1080, 60, D3DFMT_X8R8G8B8};
bool g_hasCustomDesktopMode = false;

std::atomic<uint64_t> g_statDrawCalls{0};
std::atomic<uint64_t> g_statTriangles{0};
std::atomic<uint64_t> g_statTextureUploads{0};
std::atomic<uint64_t> g_statBufferUploads{0};
std::atomic<uint64_t> g_statRTSwitches{0};
std::atomic<uint64_t> g_statPresents{0};

inline float DwordToFloat(DWORD v) {
    float f = 0.0f;
    static_assert(sizeof(f) == sizeof(v), "float/DWORD size mismatch");
    std::memcpy(&f, &v, sizeof(f));
    return f;
}

inline DWORD FloatToDword(float f) {
    DWORD v = 0;
    std::memcpy(&v, &f, sizeof(v));
    return v;
}

inline void ColorToFloat4(D3DCOLOR c, float out[4]) {
    out[0] = static_cast<float>((c >> 16) & 0xffu) / 255.0f;
    out[1] = static_cast<float>((c >> 8) & 0xffu) / 255.0f;
    out[2] = static_cast<float>(c & 0xffu) / 255.0f;
    out[3] = static_cast<float>((c >> 24) & 0xffu) / 255.0f;
}

inline UINT ComputeMipCount(UINT w, UINT h, UINT d = 1) {
    UINT m = std::max({w, h, d, 1u});
    UINT count = 1;
    while (m > 1) {
        m >>= 1;
        ++count;
    }
    return count;
}

inline UINT MipDim(UINT dim, UINT level) {
    UINT v = dim >> level;
    return v > 0 ? v : 1;
}

bool IsGLActive() {
    if (g_contextOverride >= 0) {
        return g_contextOverride != 0;
    }
    // In headless CI without a display server or current GL context, epoxy_gl_version()
    // safely checks current GLX/EGL context and returns 0.
    return epoxy_gl_version() >= 33;
}

// =============================================================================
// Pixel Format Helpers & Software Conversion / DXT Decompression
// =============================================================================

struct RGBA8 {
    uint8_t r;
    uint8_t g;
    uint8_t b;
    uint8_t a;
};

bool IsCompressedFmt(D3DFORMAT fmt) {
    return fmt == D3DFMT_DXT1 || fmt == D3DFMT_DXT2 || fmt == D3DFMT_DXT3 ||
           fmt == D3DFMT_DXT4 || fmt == D3DFMT_DXT5;
}

UINT BytesPerPixelFmt(D3DFORMAT fmt) {
    switch (fmt) {
        case D3DFMT_A8R8G8B8:
        case D3DFMT_X8R8G8B8:
        case D3DFMT_A2B10G10R10:
        case D3DFMT_G16R16:
        case D3DFMT_X8L8V8U8:
        case D3DFMT_Q8W8V8U8:
        case D3DFMT_V16U16:
        case D3DFMT_W11V11U10:
        case D3DFMT_D32:
        case D3DFMT_D24S8:
        case D3DFMT_D24X8:
        case D3DFMT_D24X4S4:
            return 4;
        case D3DFMT_R8G8B8:
            return 3;
        case D3DFMT_R5G6B5:
        case D3DFMT_X1R5G5B5:
        case D3DFMT_A1R5G5B5:
        case D3DFMT_A4R4G4B4:
        case D3DFMT_X4R4G4B4:
        case D3DFMT_A8R3G3B2:
        case D3DFMT_A8P8:
        case D3DFMT_A8L8:
        case D3DFMT_V8U8:
        case D3DFMT_L6V5U5:
        case D3DFMT_D16_LOCKABLE:
        case D3DFMT_D16:
        case D3DFMT_D15S1:
        case D3DFMT_YUY2:
        case D3DFMT_UYVY:
            return 2;
        case D3DFMT_R3G3B2:
        case D3DFMT_A8:
        case D3DFMT_P8:
        case D3DFMT_L8:
        case D3DFMT_A4L4:
            return 1;
        default:
            return 4;
    }
}

UINT BlockBytesFmt(D3DFORMAT fmt) {
    return (fmt == D3DFMT_DXT1) ? 8u : 16u;
}

UINT RowPitchFmt(D3DFORMAT fmt, UINT width) {
    if (width == 0) return 0;
    if (IsCompressedFmt(fmt)) {
        UINT blocksX = (width + 3u) / 4u;
        return blocksX * BlockBytesFmt(fmt);
    }
    return width * BytesPerPixelFmt(fmt);
}

UINT SurfaceSizeFmt(D3DFORMAT fmt, UINT width, UINT height) {
    if (width == 0 || height == 0) return 0;
    if (IsCompressedFmt(fmt)) {
        UINT blocksX = (width + 3u) / 4u;
        UINT blocksY = (height + 3u) / 4u;
        return blocksX * blocksY * BlockBytesFmt(fmt);
    }
    return RowPitchFmt(fmt, width) * height;
}

RGBA8 UnpackPixel(const uint8_t* ptr, D3DFORMAT fmt) {
    RGBA8 out = {0, 0, 0, 255};
    switch (fmt) {
        case D3DFMT_A8R8G8B8:
            out.b = ptr[0];
            out.g = ptr[1];
            out.r = ptr[2];
            out.a = ptr[3];
            break;
        case D3DFMT_X8R8G8B8:
            out.b = ptr[0];
            out.g = ptr[1];
            out.r = ptr[2];
            out.a = 255;
            break;
        case D3DFMT_R8G8B8:
            out.b = ptr[0];
            out.g = ptr[1];
            out.r = ptr[2];
            out.a = 255;
            break;
        case D3DFMT_R5G6B5: {
            uint16_t v = static_cast<uint16_t>(ptr[0] | (ptr[1] << 8));
            uint8_t r5 = static_cast<uint8_t>((v >> 11) & 0x1fu);
            uint8_t g6 = static_cast<uint8_t>((v >> 5) & 0x3fu);
            uint8_t b5 = static_cast<uint8_t>(v & 0x1fu);
            out.r = static_cast<uint8_t>((r5 << 3) | (r5 >> 2));
            out.g = static_cast<uint8_t>((g6 << 2) | (g6 >> 4));
            out.b = static_cast<uint8_t>((b5 << 3) | (b5 >> 2));
            out.a = 255;
            break;
        }
        case D3DFMT_A1R5G5B5:
        case D3DFMT_X1R5G5B5: {
            uint16_t v = static_cast<uint16_t>(ptr[0] | (ptr[1] << 8));
            uint8_t r5 = static_cast<uint8_t>((v >> 10) & 0x1fu);
            uint8_t g5 = static_cast<uint8_t>((v >> 5) & 0x1fu);
            uint8_t b5 = static_cast<uint8_t>(v & 0x1fu);
            out.r = static_cast<uint8_t>((r5 << 3) | (r5 >> 2));
            out.g = static_cast<uint8_t>((g5 << 3) | (g5 >> 2));
            out.b = static_cast<uint8_t>((b5 << 3) | (b5 >> 2));
            out.a = (fmt == D3DFMT_A1R5G5B5) ? ((v & 0x8000u) ? 255u : 0u) : 255u;
            break;
        }
        case D3DFMT_A4R4G4B4:
        case D3DFMT_X4R4G4B4: {
            uint16_t v = static_cast<uint16_t>(ptr[0] | (ptr[1] << 8));
            uint8_t a4 = static_cast<uint8_t>((v >> 12) & 0xfu);
            uint8_t r4 = static_cast<uint8_t>((v >> 8) & 0xfu);
            uint8_t g4 = static_cast<uint8_t>((v >> 4) & 0xfu);
            uint8_t b4 = static_cast<uint8_t>(v & 0xfu);
            out.r = static_cast<uint8_t>((r4 << 4) | r4);
            out.g = static_cast<uint8_t>((g4 << 4) | g4);
            out.b = static_cast<uint8_t>((b4 << 4) | b4);
            out.a = (fmt == D3DFMT_A4R4G4B4) ? static_cast<uint8_t>((a4 << 4) | a4) : 255u;
            break;
        }
        case D3DFMT_A8:
            out.r = 255;
            out.g = 255;
            out.b = 255;
            out.a = ptr[0];
            break;
        case D3DFMT_L8:
            out.r = ptr[0];
            out.g = ptr[0];
            out.b = ptr[0];
            out.a = 255;
            break;
        case D3DFMT_A8L8:
            out.r = ptr[0];
            out.g = ptr[0];
            out.b = ptr[0];
            out.a = ptr[1];
            break;
        case D3DFMT_V8U8:
            out.r = ptr[0];
            out.g = ptr[1];
            out.b = 128;
            out.a = 255;
            break;
        default:
            out.b = ptr[0];
            out.g = ptr[1];
            out.r = ptr[2];
            out.a = ptr[3];
            break;
    }
    return out;
}

void PackPixel(uint8_t* ptr, D3DFORMAT fmt, const RGBA8& c) {
    switch (fmt) {
        case D3DFMT_A8R8G8B8:
            ptr[0] = c.b;
            ptr[1] = c.g;
            ptr[2] = c.r;
            ptr[3] = c.a;
            break;
        case D3DFMT_X8R8G8B8:
            ptr[0] = c.b;
            ptr[1] = c.g;
            ptr[2] = c.r;
            ptr[3] = 255;
            break;
        case D3DFMT_R8G8B8:
            ptr[0] = c.b;
            ptr[1] = c.g;
            ptr[2] = c.r;
            break;
        case D3DFMT_R5G6B5: {
            uint16_t v = static_cast<uint16_t>(((c.r >> 3) << 11) | ((c.g >> 2) << 5) | (c.b >> 3));
            ptr[0] = static_cast<uint8_t>(v & 0xffu);
            ptr[1] = static_cast<uint8_t>((v >> 8) & 0xffu);
            break;
        }
        case D3DFMT_A1R5G5B5:
        case D3DFMT_X1R5G5B5: {
            uint16_t a1 = (fmt == D3DFMT_A1R5G5B5) ? (c.a >= 128 ? 0x8000u : 0u) : 0x8000u;
            uint16_t v = static_cast<uint16_t>(a1 | ((c.r >> 3) << 10) | ((c.g >> 3) << 5) | (c.b >> 3));
            ptr[0] = static_cast<uint8_t>(v & 0xffu);
            ptr[1] = static_cast<uint8_t>((v >> 8) & 0xffu);
            break;
        }
        case D3DFMT_A4R4G4B4:
        case D3DFMT_X4R4G4B4: {
            uint16_t a4 = (fmt == D3DFMT_A4R4G4B4) ? static_cast<uint16_t>((c.a >> 4) << 12) : 0xf000u;
            uint16_t v = static_cast<uint16_t>(a4 | ((c.r >> 4) << 8) | ((c.g >> 4) << 4) | (c.b >> 4));
            ptr[0] = static_cast<uint8_t>(v & 0xffu);
            ptr[1] = static_cast<uint8_t>((v >> 8) & 0xffu);
            break;
        }
        case D3DFMT_A8:
            ptr[0] = c.a;
            break;
        case D3DFMT_L8:
            ptr[0] = static_cast<uint8_t>((77u * c.r + 150u * c.g + 29u * c.b) >> 8);
            break;
        case D3DFMT_A8L8:
            ptr[0] = static_cast<uint8_t>((77u * c.r + 150u * c.g + 29u * c.b) >> 8);
            ptr[1] = c.a;
            break;
        case D3DFMT_V8U8:
            ptr[0] = c.r;
            ptr[1] = c.g;
            break;
        default:
            ptr[0] = c.b;
            ptr[1] = c.g;
            ptr[2] = c.r;
            ptr[3] = c.a;
            break;
    }
}

void DecodeRGB565(uint16_t c, uint8_t& r, uint8_t& g, uint8_t& b) {
    uint8_t r5 = static_cast<uint8_t>((c >> 11) & 0x1fu);
    uint8_t g6 = static_cast<uint8_t>((c >> 5) & 0x3fu);
    uint8_t b5 = static_cast<uint8_t>(c & 0x1fu);
    r = static_cast<uint8_t>((r5 << 3) | (r5 >> 2));
    g = static_cast<uint8_t>((g6 << 2) | (g6 >> 4));
    b = static_cast<uint8_t>((b5 << 3) | (b5 >> 2));
}

void DecompressDXTToRGBA8(const uint8_t* src, UINT width, UINT height, D3DFORMAT fmt, std::vector<RGBA8>& out) {
    out.assign(static_cast<size_t>(width) * height, RGBA8{0, 0, 0, 255});
    UINT blocksX = (width + 3u) / 4u;
    UINT blocksY = (height + 3u) / 4u;
    UINT blockSize = BlockBytesFmt(fmt);

    for (UINT by = 0; by < blocksY; ++by) {
        for (UINT bx = 0; bx < blocksX; ++bx) {
            const uint8_t* blk = src + (static_cast<size_t>(by) * blocksX + bx) * blockSize;
            const uint8_t* colorBlk = (fmt == D3DFMT_DXT1) ? blk : (blk + 8);

            uint16_t c0 = static_cast<uint16_t>(colorBlk[0] | (colorBlk[1] << 8));
            uint16_t c1 = static_cast<uint16_t>(colorBlk[2] | (colorBlk[3] << 8));
            RGBA8 pal[4];
            DecodeRGB565(c0, pal[0].r, pal[0].g, pal[0].b); pal[0].a = 255;
            DecodeRGB565(c1, pal[1].r, pal[1].g, pal[1].b); pal[1].a = 255;

            if (fmt != D3DFMT_DXT1 || c0 > c1) {
                pal[2] = {static_cast<uint8_t>((2u * pal[0].r + pal[1].r) / 3u),
                          static_cast<uint8_t>((2u * pal[0].g + pal[1].g) / 3u),
                          static_cast<uint8_t>((2u * pal[0].b + pal[1].b) / 3u), 255};
                pal[3] = {static_cast<uint8_t>((pal[0].r + 2u * pal[1].r) / 3u),
                          static_cast<uint8_t>((pal[0].g + 2u * pal[1].g) / 3u),
                          static_cast<uint8_t>((pal[0].b + 2u * pal[1].b) / 3u), 255};
            } else {
                pal[2] = {static_cast<uint8_t>((pal[0].r + pal[1].r) / 2u),
                          static_cast<uint8_t>((pal[0].g + pal[1].g) / 2u),
                          static_cast<uint8_t>((pal[0].b + pal[1].b) / 2u), 255};
                pal[3] = {0, 0, 0, 0};
            }

            uint32_t bits = static_cast<uint32_t>(colorBlk[4]) |
                            (static_cast<uint32_t>(colorBlk[5]) << 8) |
                            (static_cast<uint32_t>(colorBlk[6]) << 16) |
                            (static_cast<uint32_t>(colorBlk[7]) << 24);

            uint8_t alphaLut[8] = {};
            uint64_t alphaBits = 0;
            if (fmt == D3DFMT_DXT4 || fmt == D3DFMT_DXT5) {
                alphaLut[0] = blk[0];
                alphaLut[1] = blk[1];
                if (alphaLut[0] > alphaLut[1]) {
                    for (int i = 0; i < 6; ++i) {
                        alphaLut[2 + i] = static_cast<uint8_t>(((6 - i) * alphaLut[0] + (1 + i) * alphaLut[1]) / 7);
                    }
                } else {
                    for (int i = 0; i < 4; ++i) {
                        alphaLut[2 + i] = static_cast<uint8_t>(((4 - i) * alphaLut[0] + (1 + i) * alphaLut[1]) / 5);
                    }
                    alphaLut[6] = 0;
                    alphaLut[7] = 255;
                }
                for (int i = 0; i < 6; ++i) {
                    alphaBits |= static_cast<uint64_t>(blk[2 + i]) << (8 * i);
                }
            }

            for (UINT py = 0; py < 4; ++py) {
                UINT y = by * 4 + py;
                if (y >= height) continue;
                for (UINT px = 0; px < 4; ++px) {
                    UINT x = bx * 4 + px;
                    if (x >= width) continue;
                    UINT idx = py * 4 + px;
                    RGBA8 col = pal[(bits >> (2 * idx)) & 0x3u];
                    if (fmt == D3DFMT_DXT2 || fmt == D3DFMT_DXT3) {
                        uint8_t a4 = (blk[idx / 2] >> ((idx & 1u) * 4u)) & 0xfu;
                        col.a = static_cast<uint8_t>((a4 << 4) | a4);
                    } else if (fmt == D3DFMT_DXT4 || fmt == D3DFMT_DXT5) {
                        col.a = alphaLut[(alphaBits >> (3 * idx)) & 0x7u];
                    }
                    out[static_cast<size_t>(y) * width + x] = col;
                }
            }
        }
    }
}

void DecodeSurfaceToRGBA8(const uint8_t* src, UINT width, UINT height, UINT pitch, D3DFORMAT fmt, std::vector<RGBA8>& out) {
    if (IsCompressedFmt(fmt)) {
        DecompressDXTToRGBA8(src, width, height, fmt, out);
        return;
    }
    out.resize(static_cast<size_t>(width) * height);
    UINT bpp = BytesPerPixelFmt(fmt);
    for (UINT y = 0; y < height; ++y) {
        const uint8_t* row = src + static_cast<size_t>(y) * pitch;
        for (UINT x = 0; x < width; ++x) {
            out[static_cast<size_t>(y) * width + x] = UnpackPixel(row + static_cast<size_t>(x) * bpp, fmt);
        }
    }
}

// =============================================================================
// GLSL 330 Core Fixed-Function Emulation Ubershader
// =============================================================================

const char* kFixedFuncVertSrc = R"GLSL(
#version 330 core

layout(location = 0) in vec4 inPos;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec4 inDiffuse;
layout(location = 3) in vec4 inSpecular;
layout(location = 4) in vec4 inTex0;
layout(location = 5) in vec4 inTex1;

uniform mat4 uWorld;
uniform mat4 uView;
uniform mat4 uProj;
uniform mat4 uTexMat0;
uniform mat4 uTexMat1;

uniform int  uIsRHW;
uniform vec4 uViewport; // x, y, width, height

uniform int  uTexTransformFlags0;
uniform int  uTexTransformFlags1;

uniform int  uHasDiffuse;
uniform int  uHasNormal;
uniform int  uLightingEnabled;
uniform int  uColorVertex;
uniform int  uDiffuseSource;
uniform int  uAmbientSource;
uniform int  uEmissiveSource;

uniform vec4 uAmbientColor;
uniform vec4 uMatDiffuse;
uniform vec4 uMatAmbient;
uniform vec4 uMatEmissive;

uniform int  uLightEnabled[4];
uniform int  uLightType[4];
uniform vec3 uLightPos[4];
uniform vec3 uLightDir[4];
uniform vec4 uLightDiffuse[4];
uniform vec4 uLightAmbient[4];
uniform vec4 uLightAtten[4]; // atten0, atten1, atten2, range

uniform int   uFogEnable;
uniform int   uFogMode; // 0=NONE, 1=EXP, 2=EXP2, 3=LINEAR
uniform float uFogStart;
uniform float uFogEnd;
uniform float uFogDensity;

out vec4  vDiffuse;
out vec4  vSpecular;
out vec4  vTex0;
out vec4  vTex1;
out float vFogFactor;

vec4 selectColor(int src, vec4 matCol, vec4 vertDiff, vec4 vertSpec) {
    if (uColorVertex == 0) return matCol;
    if (src == 1) return vertDiff;
    if (src == 2) return vertSpec;
    return matCol;
}

vec4 transformTex(vec4 tc, mat4 m, int flags) {
    int count = flags & 0xFF;
    if (count == 0) return tc;
    vec4 t = vec4(tc.x, tc.y, (count >= 3) ? tc.z : 1.0, (count >= 4) ? tc.w : 1.0);
    vec4 res = m * t;
    if ((flags & 256) != 0 && abs(res.w) > 1e-6) {
        res.xyz /= res.w;
    }
    return res;
}

void main() {
    // D3DCOLOR is stored little-endian BGRA in memory; swizzle to RGBA.
    vec4 vertDiff = (uHasDiffuse != 0) ? inDiffuse.bgra : vec4(1.0);
    vec4 vertSpec = inSpecular.bgra;

    if (uIsRHW != 0) {
        float vw = max(uViewport.z, 1.0);
        float vh = max(uViewport.w, 1.0);
        float ndcX = ((inPos.x - uViewport.x) / vw) * 2.0 - 1.0;
        float ndcY = 1.0 - ((inPos.y - uViewport.y) / vh) * 2.0;
        float ndcZ = inPos.z * 2.0 - 1.0;
        gl_Position = vec4(ndcX, ndcY, ndcZ, 1.0);
        vDiffuse = vertDiff;
        vSpecular = vertSpec;
        vTex0 = inTex0;
        vTex1 = inTex1;
        vFogFactor = 1.0;
        return;
    }

    vec4 worldPos = uWorld * vec4(inPos.xyz, 1.0);
    vec4 viewPos  = uView * worldPos;
    vec4 clipPos  = uProj * viewPos;
    // Remap D3D8 Z clip [0, w] -> OpenGL NDC Z [-w, w].
    clipPos.z = clipPos.z * 2.0 - clipPos.w;
    gl_Position = clipPos;

    if (uLightingEnabled != 0) {
        vec3 N = (uHasNormal != 0) ? normalize(mat3(uWorld) * inNormal) : vec3(0.0, 0.0, 1.0);
        vec4 matDiff = selectColor(uDiffuseSource, uMatDiffuse, vertDiff, vertSpec);
        vec4 matAmb  = selectColor(uAmbientSource, uMatAmbient, vertDiff, vertSpec);
        vec4 matEmis = selectColor(uEmissiveSource, uMatEmissive, vertDiff, vertSpec);

        vec3 accum = matEmis.rgb + matAmb.rgb * uAmbientColor.rgb;
        for (int i = 0; i < 4; ++i) {
            if (uLightEnabled[i] == 0) continue;
            float atten = 1.0;
            vec3 L = vec3(0.0, 0.0, 1.0);
            if (uLightType[i] == 3) { // DIRECTIONAL
                L = normalize(-uLightDir[i]);
            } else { // POINT / SPOT
                vec3 toLight = uLightPos[i] - worldPos.xyz;
                float d = length(toLight);
                if (uLightAtten[i].w > 0.0 && d > uLightAtten[i].w) continue;
                L = (d > 1e-6) ? (toLight / d) : vec3(0.0, 0.0, 1.0);
                float denom = uLightAtten[i].x + uLightAtten[i].y * d + uLightAtten[i].z * d * d;
                atten = (denom > 1e-6) ? (1.0 / denom) : 1.0;
            }
            float ndotl = max(dot(N, L), 0.0);
            accum += atten * (matAmb.rgb * uLightAmbient[i].rgb + matDiff.rgb * uLightDiffuse[i].rgb * ndotl);
        }
        vDiffuse = vec4(clamp(accum, 0.0, 1.0), matDiff.a);
    } else {
        vDiffuse = vertDiff;
    }

    vSpecular = vertSpec;
    vTex0 = transformTex(inTex0, uTexMat0, uTexTransformFlags0);
    vTex1 = transformTex(inTex1, uTexMat1, uTexTransformFlags1);

    float fog = 1.0;
    if (uFogEnable != 0 && uFogMode != 0) {
        float dist = abs(viewPos.z);
        if (uFogMode == 3) { // LINEAR
            float denom = max(uFogEnd - uFogStart, 1e-5);
            fog = clamp((uFogEnd - dist) / denom, 0.0, 1.0);
        } else if (uFogMode == 1) { // EXP
            fog = clamp(exp(-uFogDensity * dist), 0.0, 1.0);
        } else if (uFogMode == 2) { // EXP2
            float f = uFogDensity * dist;
            fog = clamp(exp(-(f * f)), 0.0, 1.0);
        }
    }
    vFogFactor = fog;
}
)GLSL";

const char* kFixedFuncFragSrc = R"GLSL(
#version 330 core

in vec4  vDiffuse;
in vec4  vSpecular;
in vec4  vTex0;
in vec4  vTex1;
in float vFogFactor;

uniform sampler2D uTex0;
uniform sampler2D uTex1;
uniform int uHasTex0;
uniform int uHasTex1;

uniform int  uColorOp[2];
uniform int  uColorArg1[2];
uniform int  uColorArg2[2];
uniform int  uAlphaOp[2];
uniform int  uAlphaArg1[2];
uniform int  uAlphaArg2[2];
uniform vec4 uTextureFactor;

uniform int   uAlphaTestEnable;
uniform int   uAlphaFunc; // D3DCMP_*
uniform float uAlphaRef;

uniform int  uFogEnable;
uniform vec4 uFogColor;

out vec4 fragColor;

vec4 resolveArg(int arg, vec4 currentCol, vec4 texCol) {
    int sel = arg & 0xF;
    vec4 v = currentCol;
    if (sel == 0)      v = vDiffuse;
    else if (sel == 1) v = currentCol;
    else if (sel == 2) v = texCol;
    else if (sel == 3) v = uTextureFactor;
    else if (sel == 4) v = vSpecular;

    if ((arg & 0x10) != 0) { // D3DTA_COMPLEMENT
        v = vec4(1.0) - v;
    }
    if ((arg & 0x20) != 0) { // D3DTA_ALPHAREPLICATE
        v = vec4(v.a);
    }
    return v;
}

vec3 applyColorOp(int op, vec4 a1, vec4 a2, vec4 currentCol, vec4 texCol) {
    if (op == 2)  return a1.rgb;                                              // SELECTARG1
    if (op == 3)  return a2.rgb;                                              // SELECTARG2
    if (op == 4)  return a1.rgb * a2.rgb;                                     // MODULATE
    if (op == 5)  return clamp(a1.rgb * a2.rgb * 2.0, 0.0, 1.0);              // MODULATE2X
    if (op == 6)  return clamp(a1.rgb * a2.rgb * 4.0, 0.0, 1.0);              // MODULATE4X
    if (op == 7)  return clamp(a1.rgb + a2.rgb, 0.0, 1.0);                    // ADD
    if (op == 8)  return clamp(a1.rgb + a2.rgb - vec3(0.5), 0.0, 1.0);        // ADDSIGNED
    if (op == 9)  return clamp((a1.rgb + a2.rgb - vec3(0.5)) * 2.0, 0.0, 1.0);// ADDSIGNED2X
    if (op == 10) return clamp(a1.rgb - a2.rgb, 0.0, 1.0);                    // SUBTRACT
    if (op == 11) return clamp(a1.rgb + a2.rgb - a1.rgb * a2.rgb, 0.0, 1.0);  // ADDSMOOTH
    if (op == 12) return mix(a2.rgb, a1.rgb, vDiffuse.a);                     // BLENDDIFFUSEALPHA
    if (op == 13) return mix(a2.rgb, a1.rgb, texCol.a);                       // BLENDTEXTUREALPHA
    if (op == 14) return mix(a2.rgb, a1.rgb, uTextureFactor.a);               // BLENDFACTORALPHA
    if (op == 16) return mix(a2.rgb, a1.rgb, currentCol.a);                   // BLENDCURRENTALPHA
    if (op == 18) return clamp(a1.rgb + a1.a * a2.rgb, 0.0, 1.0);             // MODULATEALPHA_ADDCOLOR
    if (op == 19) return clamp(a1.rgb * a2.rgb + vec3(a1.a), 0.0, 1.0);       // MODULATECOLOR_ADDALPHA
    if (op == 24) {                                                           // DOTPRODUCT3
        float d = clamp(dot(a1.rgb * 2.0 - vec3(1.0), a2.rgb * 2.0 - vec3(1.0)), 0.0, 1.0);
        return vec3(d);
    }
    return a1.rgb;
}

float applyAlphaOp(int op, vec4 a1, vec4 a2, vec4 currentCol, vec4 texCol) {
    if (op == 2)  return a1.a;
    if (op == 3)  return a2.a;
    if (op == 4)  return a1.a * a2.a;
    if (op == 5)  return clamp(a1.a * a2.a * 2.0, 0.0, 1.0);
    if (op == 6)  return clamp(a1.a * a2.a * 4.0, 0.0, 1.0);
    if (op == 7)  return clamp(a1.a + a2.a, 0.0, 1.0);
    if (op == 8)  return clamp(a1.a + a2.a - 0.5, 0.0, 1.0);
    if (op == 10) return clamp(a1.a - a2.a, 0.0, 1.0);
    if (op == 12) return mix(a2.a, a1.a, vDiffuse.a);
    if (op == 13) return mix(a2.a, a1.a, texCol.a);
    if (op == 14) return mix(a2.a, a1.a, uTextureFactor.a);
    if (op == 16) return mix(a2.a, a1.a, currentCol.a);
    return a1.a;
}

bool passesAlphaTest(float a) {
    if (uAlphaTestEnable == 0) return true;
    if (uAlphaFunc == 1) return false;              // NEVER
    if (uAlphaFunc == 2) return a <  uAlphaRef;     // LESS
    if (uAlphaFunc == 3) return abs(a - uAlphaRef) < (0.5 / 255.0); // EQUAL
    if (uAlphaFunc == 4) return a <= uAlphaRef;     // LESSEQUAL
    if (uAlphaFunc == 5) return a >  uAlphaRef;     // GREATER
    if (uAlphaFunc == 6) return abs(a - uAlphaRef) >= (0.5 / 255.0);// NOTEQUAL
    if (uAlphaFunc == 7) return a >= uAlphaRef;     // GREATEREQUAL
    return true;                                    // ALWAYS
}

void main() {
    vec4 current = vDiffuse;
    vec4 t0 = (uHasTex0 != 0) ? texture(uTex0, vTex0.xy) : vec4(1.0);
    vec4 t1 = (uHasTex1 != 0) ? texture(uTex1, vTex1.xy) : vec4(1.0);

    for (int stage = 0; stage < 2; ++stage) {
        if (uColorOp[stage] == 1) break; // D3DTOP_DISABLE
        vec4 texCol = (stage == 0) ? t0 : t1;
        vec4 c1 = resolveArg(uColorArg1[stage], current, texCol);
        vec4 c2 = resolveArg(uColorArg2[stage], current, texCol);
        vec3 outRgb = applyColorOp(uColorOp[stage], c1, c2, current, texCol);

        float outA = current.a;
        if (uAlphaOp[stage] != 1) {
            vec4 a1 = resolveArg(uAlphaArg1[stage], current, texCol);
            vec4 a2 = resolveArg(uAlphaArg2[stage], current, texCol);
            outA = applyAlphaOp(uAlphaOp[stage], a1, a2, current, texCol);
        }
        current = vec4(outRgb, outA);
    }

    if (!passesAlphaTest(current.a)) {
        discard;
    }

    if (uFogEnable != 0) {
        current.rgb = mix(uFogColor.rgb, current.rgb, clamp(vFogFactor, 0.0, 1.0));
    }

    fragColor = current;
}
)GLSL";

// =============================================================================
// GL Enum Translation Helpers
// =============================================================================

GLenum ToGLBlend(DWORD b) {
    switch (b) {
        case D3DBLEND_ZERO:            return GL_ZERO;
        case D3DBLEND_ONE:             return GL_ONE;
        case D3DBLEND_SRCCOLOR:        return GL_SRC_COLOR;
        case D3DBLEND_INVSRCCOLOR:     return GL_ONE_MINUS_SRC_COLOR;
        case D3DBLEND_SRCALPHA:        return GL_SRC_ALPHA;
        case D3DBLEND_INVSRCALPHA:     return GL_ONE_MINUS_SRC_ALPHA;
        case D3DBLEND_DESTALPHA:       return GL_DST_ALPHA;
        case D3DBLEND_INVDESTALPHA:    return GL_ONE_MINUS_DST_ALPHA;
        case D3DBLEND_DESTCOLOR:       return GL_DST_COLOR;
        case D3DBLEND_INVDESTCOLOR:    return GL_ONE_MINUS_DST_COLOR;
        case D3DBLEND_SRCALPHASAT:     return GL_SRC_ALPHA_SATURATE;
        case D3DBLEND_BOTHSRCALPHA:    return GL_SRC_ALPHA;
        case D3DBLEND_BOTHINVSRCALPHA: return GL_ONE_MINUS_SRC_ALPHA;
        default:                       return GL_ONE;
    }
}

GLenum ToGLBlendOp(DWORD op) {
    switch (op) {
        case D3DBLENDOP_ADD:         return GL_FUNC_ADD;
        case D3DBLENDOP_SUBTRACT:    return GL_FUNC_SUBTRACT;
        case D3DBLENDOP_REVSUBTRACT: return GL_FUNC_REVERSE_SUBTRACT;
        case D3DBLENDOP_MIN:         return GL_MIN;
        case D3DBLENDOP_MAX:         return GL_MAX;
        default:                     return GL_FUNC_ADD;
    }
}

GLenum ToGLCompare(DWORD fn) {
    switch (fn) {
        case D3DCMP_NEVER:        return GL_NEVER;
        case D3DCMP_LESS:         return GL_LESS;
        case D3DCMP_EQUAL:        return GL_EQUAL;
        case D3DCMP_LESSEQUAL:    return GL_LEQUAL;
        case D3DCMP_GREATER:      return GL_GREATER;
        case D3DCMP_NOTEQUAL:     return GL_NOTEQUAL;
        case D3DCMP_GREATEREQUAL: return GL_GEQUAL;
        case D3DCMP_ALWAYS:       return GL_ALWAYS;
        default:                  return GL_LEQUAL;
    }
}

GLenum ToGLStencilOp(DWORD op) {
    switch (op) {
        case D3DSTENCILOP_KEEP:    return GL_KEEP;
        case D3DSTENCILOP_ZERO:    return GL_ZERO;
        case D3DSTENCILOP_REPLACE: return GL_REPLACE;
        case D3DSTENCILOP_INCRSAT: return GL_INCR;
        case D3DSTENCILOP_DECRSAT: return GL_DECR;
        case D3DSTENCILOP_INVERT:  return GL_INVERT;
        case D3DSTENCILOP_INCR:    return GL_INCR_WRAP;
        case D3DSTENCILOP_DECR:    return GL_DECR_WRAP;
        default:                   return GL_KEEP;
    }
}

GLenum ToGLWrap(DWORD addr) {
    switch (addr) {
        case D3DTADDRESS_WRAP:       return GL_REPEAT;
        case D3DTADDRESS_MIRROR:     return GL_MIRRORED_REPEAT;
        case D3DTADDRESS_CLAMP:      return GL_CLAMP_TO_EDGE;
        case D3DTADDRESS_BORDER:     return GL_CLAMP_TO_BORDER;
        case D3DTADDRESS_MIRRORONCE: return GL_MIRRORED_REPEAT;
        default:                     return GL_REPEAT;
    }
}

GLenum ToGLPrimType(D3DPRIMITIVETYPE pt) {
    switch (pt) {
        case D3DPT_POINTLIST:     return GL_POINTS;
        case D3DPT_LINELIST:      return GL_LINES;
        case D3DPT_LINESTRIP:     return GL_LINE_STRIP;
        case D3DPT_TRIANGLELIST:  return GL_TRIANGLES;
        case D3DPT_TRIANGLESTRIP: return GL_TRIANGLE_STRIP;
        case D3DPT_TRIANGLEFAN:   return GL_TRIANGLE_FAN;
        default:                  return GL_TRIANGLES;
    }
}

UINT PrimCountToVertexCount(D3DPRIMITIVETYPE pt, UINT primCount) {
    if (primCount == 0) return 0;
    switch (pt) {
        case D3DPT_POINTLIST:     return primCount;
        case D3DPT_LINELIST:      return primCount * 2;
        case D3DPT_LINESTRIP:     return primCount + 1;
        case D3DPT_TRIANGLELIST:  return primCount * 3;
        case D3DPT_TRIANGLESTRIP: return primCount + 2;
        case D3DPT_TRIANGLEFAN:   return primCount + 2;
        default:                  return 0;
    }
}

GLenum ToGLCompressedInternalFormat(D3DFORMAT fmt) {
    switch (fmt) {
        case D3DFMT_DXT1: return GL_COMPRESSED_RGBA_S3TC_DXT1_EXT;
        case D3DFMT_DXT2:
        case D3DFMT_DXT3: return GL_COMPRESSED_RGBA_S3TC_DXT3_EXT;
        case D3DFMT_DXT4:
        case D3DFMT_DXT5: return GL_COMPRESSED_RGBA_S3TC_DXT5_EXT;
        default:          return 0;
    }
}

// =============================================================================
// Forward Declarations of Concrete GL3 Classes
// =============================================================================

class GL3Direct3D;
class GL3Device;
class GL3Surface;
class GL3Volume;
class GL3Texture;
class GL3CubeTexture;
class GL3VolumeTexture;
class GL3VertexBuffer;
class GL3IndexBuffer;
class GL3SwapChain;

// =============================================================================
// RefCounted COM Helper & ID3DXBuffer Implementation
// =============================================================================

class GL3ShaderBuffer final : public ID3DXBuffer {
public:
    explicit GL3ShaderBuffer(std::vector<uint8_t> data) : m_data(std::move(data)) {}

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID, void** ppvObj) override {
        if (!ppvObj) return E_INVALIDARG;
        *ppvObj = this;
        AddRef();
        return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++m_refCount; }
    ULONG STDMETHODCALLTYPE Release() override {
        ULONG r = --m_refCount;
        if (r == 0) delete this;
        return r;
    }
    LPVOID STDMETHODCALLTYPE GetBufferPointer() override {
        return m_data.empty() ? nullptr : m_data.data();
    }
    DWORD STDMETHODCALLTYPE GetBufferSize() override {
        return static_cast<DWORD>(m_data.size());
    }

private:
    std::atomic<ULONG> m_refCount{1};
    std::vector<uint8_t> m_data;
};

// =============================================================================
// GL3Surface (2D Surface, Texture Mip Level, RenderTarget, DepthStencil)
// =============================================================================

class GL3Surface final : public IDirect3DSurface8 {
public:
    GL3Surface(GL3Device* dev, UINT width, UINT height, D3DFORMAT format,
               DWORD usage, D3DPOOL pool, D3DMULTISAMPLE_TYPE msaa = D3DMULTISAMPLE_NONE)
        : m_device(dev) {
        m_desc.Format = format;
        m_desc.Type = D3DRTYPE_SURFACE;
        m_desc.Usage = usage;
        m_desc.Pool = pool;
        m_desc.MultiSampleType = msaa;
        m_desc.Width = width;
        m_desc.Height = height;
        m_pitch = RowPitchFmt(format, width);
        m_desc.Size = SurfaceSizeFmt(format, width, height);
        m_data.resize(m_desc.Size, 0);
    }

    ~GL3Surface() override {
        if (m_glRenderbuffer != 0 && IsGLActive()) {
            glDeleteRenderbuffers(1, &m_glRenderbuffer);
            m_glRenderbuffer = 0;
        }
    }

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID, void** ppvObj) override {
        if (!ppvObj) return E_INVALIDARG;
        *ppvObj = this;
        AddRef();
        return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++m_refCount; }
    ULONG STDMETHODCALLTYPE Release() override {
        ULONG r = --m_refCount;
        if (r == 0) delete this;
        return r;
    }

    HRESULT STDMETHODCALLTYPE GetDevice(IDirect3DDevice8** ppDevice) override;
    HRESULT STDMETHODCALLTYPE SetPrivateData(REFIID, CONST void*, DWORD, DWORD) override { return D3D_OK; }
    HRESULT STDMETHODCALLTYPE GetPrivateData(REFIID, void*, DWORD*) override { return D3DERR_NOTFOUND; }
    HRESULT STDMETHODCALLTYPE FreePrivateData(REFIID) override { return D3D_OK; }
    HRESULT STDMETHODCALLTYPE GetContainer(REFIID, void** ppContainer) override {
        if (!ppContainer) return D3DERR_INVALIDCALL;
        *ppContainer = nullptr;
        return E_NOINTERFACE;
    }
    HRESULT STDMETHODCALLTYPE GetDesc(D3DSURFACE_DESC* pDesc) override {
        if (!pDesc) return D3DERR_INVALIDCALL;
        *pDesc = m_desc;
        return D3D_OK;
    }
    HRESULT STDMETHODCALLTYPE LockRect(D3DLOCKED_RECT* pLockedRect, CONST RECT* pRect, DWORD Flags) override {
        if (!pLockedRect) return D3DERR_INVALIDCALL;
        m_lockReadOnly = (Flags & D3DLOCK_READONLY) != 0;
        pLockedRect->Pitch = static_cast<INT>(m_pitch);
        if (m_data.empty()) {
            pLockedRect->pBits = nullptr;
            return D3D_OK;
        }
        size_t offset = 0;
        if (pRect) {
            if (IsCompressedFmt(m_desc.Format)) {
                UINT bx = static_cast<UINT>(std::max<LONG>(0, pRect->left)) / 4u;
                UINT by = static_cast<UINT>(std::max<LONG>(0, pRect->top)) / 4u;
                offset = static_cast<size_t>(by) * m_pitch + static_cast<size_t>(bx) * BlockBytesFmt(m_desc.Format);
            } else {
                UINT x = static_cast<UINT>(std::max<LONG>(0, pRect->left));
                UINT y = static_cast<UINT>(std::max<LONG>(0, pRect->top));
                offset = static_cast<size_t>(y) * m_pitch + static_cast<size_t>(x) * BytesPerPixelFmt(m_desc.Format);
            }
            if (offset >= m_data.size()) offset = 0;
        }
        pLockedRect->pBits = m_data.data() + offset;
        return D3D_OK;
    }
    HRESULT STDMETHODCALLTYPE UnlockRect() override {
        if (!m_lockReadOnly) {
            m_dirty = true;
            NotifyOwnerDirty();
        }
        m_lockReadOnly = false;
        return D3D_OK;
    }

    // Internal accessors
    const D3DSURFACE_DESC& Desc() const { return m_desc; }
    UINT Pitch() const { return m_pitch; }
    uint8_t* Data() { return m_data.data(); }
    const uint8_t* Data() const { return m_data.data(); }
    size_t DataSize() const { return m_data.size(); }
    bool IsDirty() const { return m_dirty; }
    void ClearDirty() { m_dirty = false; }
    void MarkDirty() { m_dirty = true; NotifyOwnerDirty(); }

    void SetOwnerTexture(GL3Texture* tex, UINT level) {
        m_ownerTexture = tex;
        m_ownerLevel = level;
    }
    void SetOwnerCube(GL3CubeTexture* cube, D3DCUBEMAP_FACES face, UINT level) {
        m_ownerCube = cube;
        m_ownerFace = face;
        m_ownerLevel = level;
    }
    void ClearOwner() {
        m_ownerTexture = nullptr;
        m_ownerCube = nullptr;
    }
    GL3Texture* OwnerTexture() const { return m_ownerTexture; }
    UINT OwnerLevel() const { return m_ownerLevel; }

    GLuint EnsureGLRenderbuffer() {
        if (!IsGLActive()) return 0;
        if (m_glRenderbuffer == 0) {
            glGenRenderbuffers(1, &m_glRenderbuffer);
            glBindRenderbuffer(GL_RENDERBUFFER, m_glRenderbuffer);
            GLenum internalFmt = GL_RGBA8;
            if ((m_desc.Usage & D3DUSAGE_DEPTHSTENCIL) != 0 ||
                m_desc.Format == D3DFMT_D24S8 || m_desc.Format == D3DFMT_D24X8 ||
                m_desc.Format == D3DFMT_D24X4S4 || m_desc.Format == D3DFMT_D32 ||
                m_desc.Format == D3DFMT_D16 || m_desc.Format == D3DFMT_D16_LOCKABLE ||
                m_desc.Format == D3DFMT_D15S1) {
                internalFmt = GL_DEPTH24_STENCIL8;
            }
            glRenderbufferStorage(GL_RENDERBUFFER, internalFmt,
                                  static_cast<GLsizei>(std::max(1u, m_desc.Width)),
                                  static_cast<GLsizei>(std::max(1u, m_desc.Height)));
            glBindRenderbuffer(GL_RENDERBUFFER, 0);
        }
        return m_glRenderbuffer;
    }

private:
    void NotifyOwnerDirty();

    std::atomic<ULONG> m_refCount{1};
    GL3Device* m_device = nullptr;
    D3DSURFACE_DESC m_desc{};
    UINT m_pitch = 0;
    std::vector<uint8_t> m_data;
    bool m_dirty = true;
    bool m_lockReadOnly = false;
    GL3Texture* m_ownerTexture = nullptr;
    GL3CubeTexture* m_ownerCube = nullptr;
    D3DCUBEMAP_FACES m_ownerFace = D3DCUBEMAP_FACE_POSITIVE_X;
    UINT m_ownerLevel = 0;
    GLuint m_glRenderbuffer = 0;
};

// =============================================================================
// GL3Volume (3D Volume Mip Level)
// =============================================================================

class GL3Volume final : public IDirect3DVolume8 {
public:
    GL3Volume(GL3Device* dev, UINT w, UINT h, UINT d, D3DFORMAT fmt, DWORD usage, D3DPOOL pool)
        : m_device(dev) {
        m_desc.Format = fmt;
        m_desc.Type = D3DRTYPE_VOLUME;
        m_desc.Usage = usage;
        m_desc.Pool = pool;
        m_desc.Width = w;
        m_desc.Height = h;
        m_desc.Depth = d;
        m_rowPitch = RowPitchFmt(fmt, w);
        m_slicePitch = SurfaceSizeFmt(fmt, w, h);
        m_desc.Size = m_slicePitch * d;
        m_data.resize(m_desc.Size, 0);
    }

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID, void** ppvObj) override {
        if (!ppvObj) return E_INVALIDARG;
        *ppvObj = this;
        AddRef();
        return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++m_refCount; }
    ULONG STDMETHODCALLTYPE Release() override {
        ULONG r = --m_refCount;
        if (r == 0) delete this;
        return r;
    }
    HRESULT STDMETHODCALLTYPE GetDevice(IDirect3DDevice8** ppDevice) override;
    HRESULT STDMETHODCALLTYPE SetPrivateData(REFIID, CONST void*, DWORD, DWORD) override { return D3D_OK; }
    HRESULT STDMETHODCALLTYPE GetPrivateData(REFIID, void*, DWORD*) override { return D3DERR_NOTFOUND; }
    HRESULT STDMETHODCALLTYPE FreePrivateData(REFIID) override { return D3D_OK; }
    HRESULT STDMETHODCALLTYPE GetContainer(REFIID, void** ppContainer) override {
        if (!ppContainer) return D3DERR_INVALIDCALL;
        *ppContainer = nullptr;
        return E_NOINTERFACE;
    }
    HRESULT STDMETHODCALLTYPE GetDesc(D3DVOLUME_DESC* pDesc) override {
        if (!pDesc) return D3DERR_INVALIDCALL;
        *pDesc = m_desc;
        return D3D_OK;
    }
    HRESULT STDMETHODCALLTYPE LockBox(D3DLOCKED_BOX* pLockedVolume, CONST D3DBOX* pBox, DWORD Flags) override {
        if (!pLockedVolume) return D3DERR_INVALIDCALL;
        m_lockReadOnly = (Flags & D3DLOCK_READONLY) != 0;
        pLockedVolume->RowPitch = static_cast<INT>(m_rowPitch);
        pLockedVolume->SlicePitch = static_cast<INT>(m_slicePitch);
        size_t offset = 0;
        if (pBox) {
            offset = static_cast<size_t>(pBox->Front) * m_slicePitch +
                     static_cast<size_t>(pBox->Top) * m_rowPitch +
                     static_cast<size_t>(pBox->Left) * BytesPerPixelFmt(m_desc.Format);
            if (offset >= m_data.size()) offset = 0;
        }
        pLockedVolume->pBits = m_data.empty() ? nullptr : (m_data.data() + offset);
        return D3D_OK;
    }
    HRESULT STDMETHODCALLTYPE UnlockBox() override {
        if (!m_lockReadOnly) m_dirty = true;
        m_lockReadOnly = false;
        return D3D_OK;
    }

    const D3DVOLUME_DESC& Desc() const { return m_desc; }
    const uint8_t* Data() const { return m_data.data(); }
    bool IsDirty() const { return m_dirty; }
    void ClearDirty() { m_dirty = false; }

private:
    std::atomic<ULONG> m_refCount{1};
    GL3Device* m_device = nullptr;
    D3DVOLUME_DESC m_desc{};
    UINT m_rowPitch = 0;
    UINT m_slicePitch = 0;
    std::vector<uint8_t> m_data;
    bool m_dirty = true;
    bool m_lockReadOnly = false;
};

// =============================================================================
// GL3Texture (2D Texture + Mip Chain + GL_TEXTURE_2D Upload)
// =============================================================================

void Upload2DMipToGL(GLenum target, GLint level, GL3Surface* surf) {
    const D3DSURFACE_DESC& d = surf->Desc();
    GLsizei w = static_cast<GLsizei>(std::max(1u, d.Width));
    GLsizei h = static_cast<GLsizei>(std::max(1u, d.Height));

    if (IsCompressedFmt(d.Format)) {
        GLenum cfmt = ToGLCompressedInternalFormat(d.Format);
        if (cfmt != 0 && epoxy_has_gl_extension("GL_EXT_texture_compression_s3tc")) {
            glCompressedTexImage2D(target, level, cfmt, w, h, 0,
                                   static_cast<GLsizei>(surf->DataSize()), surf->Data());
            return;
        }
        // Fallback: software decompress to RGBA8
        std::vector<RGBA8> rgba;
        DecompressDXTToRGBA8(surf->Data(), d.Width, d.Height, d.Format, rgba);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexImage2D(target, level, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
        return;
    }

    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    if (d.Format == D3DFMT_A8R8G8B8) {
        glTexImage2D(target, level, GL_RGBA8, w, h, 0, GL_BGRA, GL_UNSIGNED_BYTE, surf->Data());
    } else if (d.Format == D3DFMT_X8R8G8B8) {
        std::vector<RGBA8> rgba;
        DecodeSurfaceToRGBA8(surf->Data(), d.Width, d.Height, surf->Pitch(), d.Format, rgba);
        glTexImage2D(target, level, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
    } else if (d.Format == D3DFMT_R5G6B5) {
        glTexImage2D(target, level, GL_RGB8, w, h, 0, GL_RGB, GL_UNSIGNED_SHORT_5_6_5, surf->Data());
    } else if (d.Format == D3DFMT_D24S8 || d.Format == D3DFMT_D24X8 ||
               d.Format == D3DFMT_D16 || d.Format == D3DFMT_D32) {
        glTexImage2D(target, level, GL_DEPTH24_STENCIL8, w, h, 0, GL_DEPTH_STENCIL, GL_UNSIGNED_INT_24_8, nullptr);
    } else {
        std::vector<RGBA8> rgba;
        DecodeSurfaceToRGBA8(surf->Data(), d.Width, d.Height, surf->Pitch(), d.Format, rgba);
        glTexImage2D(target, level, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
    }
}

class GL3Texture final : public IDirect3DTexture8 {
public:
    GL3Texture(GL3Device* dev, UINT width, UINT height, UINT levels, DWORD usage, D3DFORMAT format, D3DPOOL pool)
        : m_device(dev), m_usage(usage), m_format(format), m_pool(pool) {
        UINT actualLevels = (levels == 0) ? ComputeMipCount(width, height) : levels;
        m_levels.reserve(actualLevels);
        for (UINT i = 0; i < actualLevels; ++i) {
            auto* s = new GL3Surface(dev, MipDim(width, i), MipDim(height, i), format, usage, pool);
            s->SetOwnerTexture(this, i);
            m_levels.push_back(s);
        }
    }

    ~GL3Texture() override {
        for (auto* s : m_levels) {
            s->ClearOwner();
            s->Release();
        }
        if (m_glTex != 0 && IsGLActive()) {
            glDeleteTextures(1, &m_glTex);
            m_glTex = 0;
        }
    }

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID, void** ppvObj) override {
        if (!ppvObj) return E_INVALIDARG;
        *ppvObj = this;
        AddRef();
        return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++m_refCount; }
    ULONG STDMETHODCALLTYPE Release() override {
        ULONG r = --m_refCount;
        if (r == 0) delete this;
        return r;
    }
    HRESULT STDMETHODCALLTYPE GetDevice(IDirect3DDevice8** ppDevice) override;
    HRESULT STDMETHODCALLTYPE SetPrivateData(REFIID, CONST void*, DWORD, DWORD) override { return D3D_OK; }
    HRESULT STDMETHODCALLTYPE GetPrivateData(REFIID, void*, DWORD*) override { return D3DERR_NOTFOUND; }
    HRESULT STDMETHODCALLTYPE FreePrivateData(REFIID) override { return D3D_OK; }
    DWORD STDMETHODCALLTYPE SetPriority(DWORD p) override { DWORD old = m_priority; m_priority = p; return old; }
    DWORD STDMETHODCALLTYPE GetPriority() override { return m_priority; }
    void STDMETHODCALLTYPE PreLoad() override { SyncToGL(); }
    D3DRESOURCETYPE STDMETHODCALLTYPE GetType() override { return D3DRTYPE_TEXTURE; }
    DWORD STDMETHODCALLTYPE SetLOD(DWORD l) override { DWORD old = m_lod; m_lod = l; return old; }
    DWORD STDMETHODCALLTYPE GetLOD() override { return m_lod; }
    DWORD STDMETHODCALLTYPE GetLevelCount() override { return static_cast<DWORD>(m_levels.size()); }

    HRESULT STDMETHODCALLTYPE GetLevelDesc(UINT Level, D3DSURFACE_DESC* pDesc) override {
        if (!pDesc || Level >= m_levels.size()) return D3DERR_INVALIDCALL;
        return m_levels[Level]->GetDesc(pDesc);
    }
    HRESULT STDMETHODCALLTYPE GetSurfaceLevel(UINT Level, IDirect3DSurface8** ppSurfaceLevel) override {
        if (!ppSurfaceLevel || Level >= m_levels.size()) return D3DERR_INVALIDCALL;
        m_levels[Level]->AddRef();
        *ppSurfaceLevel = m_levels[Level];
        return D3D_OK;
    }
    HRESULT STDMETHODCALLTYPE LockRect(UINT Level, D3DLOCKED_RECT* pLockedRect, CONST RECT* pRect, DWORD Flags) override {
        if (Level >= m_levels.size()) return D3DERR_INVALIDCALL;
        return m_levels[Level]->LockRect(pLockedRect, pRect, Flags);
    }
    HRESULT STDMETHODCALLTYPE UnlockRect(UINT Level) override {
        if (Level >= m_levels.size()) return D3DERR_INVALIDCALL;
        return m_levels[Level]->UnlockRect();
    }
    HRESULT STDMETHODCALLTYPE AddDirtyRect(CONST RECT*) override {
        if (!m_levels.empty()) m_levels[0]->MarkDirty();
        m_anyDirty = true;
        return D3D_OK;
    }

    void MarkDirty() { m_anyDirty = true; }
    GL3Surface* SurfaceLevel(UINT level) const {
        return level < m_levels.size() ? m_levels[level] : nullptr;
    }
    D3DFORMAT Format() const { return m_format; }
    DWORD Usage() const { return m_usage; }
    D3DPOOL Pool() const { return m_pool; }

    GLuint SyncToGL() {
        if (!IsGLActive()) return 0;
        bool created = false;
        if (m_glTex == 0) {
            glGenTextures(1, &m_glTex);
            created = true;
            m_anyDirty = true;
        }
        if (m_anyDirty) {
            glBindTexture(GL_TEXTURE_2D, m_glTex);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_BASE_LEVEL, 0);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL,
                            static_cast<GLint>(m_levels.empty() ? 0 : m_levels.size() - 1));
            for (UINT i = 0; i < m_levels.size(); ++i) {
                if (created || m_levels[i]->IsDirty()) {
                    Upload2DMipToGL(GL_TEXTURE_2D, static_cast<GLint>(i), m_levels[i]);
                    m_levels[i]->ClearDirty();
                    ++g_statTextureUploads;
                }
            }
            m_anyDirty = false;
        }
        return m_glTex;
    }

private:
    std::atomic<ULONG> m_refCount{1};
    GL3Device* m_device = nullptr;
    DWORD m_usage = 0;
    D3DFORMAT m_format = D3DFMT_UNKNOWN;
    D3DPOOL m_pool = D3DPOOL_MANAGED;
    DWORD m_priority = 0;
    DWORD m_lod = 0;
    std::vector<GL3Surface*> m_levels;
    GLuint m_glTex = 0;
    bool m_anyDirty = true;
};

// =============================================================================
// GL3CubeTexture
// =============================================================================

class GL3CubeTexture final : public IDirect3DCubeTexture8 {
public:
    GL3CubeTexture(GL3Device* dev, UINT edgeLength, UINT levels, DWORD usage, D3DFORMAT format, D3DPOOL pool)
        : m_device(dev) {
        m_levelCount = (levels == 0) ? ComputeMipCount(edgeLength, edgeLength) : levels;
        for (UINT f = 0; f < 6; ++f) {
            m_faces[f].reserve(m_levelCount);
            for (UINT i = 0; i < m_levelCount; ++i) {
                UINT dim = MipDim(edgeLength, i);
                auto* s = new GL3Surface(dev, dim, dim, format, usage, pool);
                s->SetOwnerCube(this, static_cast<D3DCUBEMAP_FACES>(f), i);
                m_faces[f].push_back(s);
            }
        }
    }

    ~GL3CubeTexture() override {
        for (UINT f = 0; f < 6; ++f) {
            for (auto* s : m_faces[f]) {
                s->ClearOwner();
                s->Release();
            }
        }
        if (m_glTex != 0 && IsGLActive()) {
            glDeleteTextures(1, &m_glTex);
            m_glTex = 0;
        }
    }

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID, void** ppvObj) override {
        if (!ppvObj) return E_INVALIDARG;
        *ppvObj = this;
        AddRef();
        return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++m_refCount; }
    ULONG STDMETHODCALLTYPE Release() override {
        ULONG r = --m_refCount;
        if (r == 0) delete this;
        return r;
    }
    HRESULT STDMETHODCALLTYPE GetDevice(IDirect3DDevice8** ppDevice) override;
    HRESULT STDMETHODCALLTYPE SetPrivateData(REFIID, CONST void*, DWORD, DWORD) override { return D3D_OK; }
    HRESULT STDMETHODCALLTYPE GetPrivateData(REFIID, void*, DWORD*) override { return D3DERR_NOTFOUND; }
    HRESULT STDMETHODCALLTYPE FreePrivateData(REFIID) override { return D3D_OK; }
    DWORD STDMETHODCALLTYPE SetPriority(DWORD p) override { DWORD old = m_priority; m_priority = p; return old; }
    DWORD STDMETHODCALLTYPE GetPriority() override { return m_priority; }
    void STDMETHODCALLTYPE PreLoad() override { SyncToGL(); }
    D3DRESOURCETYPE STDMETHODCALLTYPE GetType() override { return D3DRTYPE_CUBETEXTURE; }
    DWORD STDMETHODCALLTYPE SetLOD(DWORD l) override { DWORD old = m_lod; m_lod = l; return old; }
    DWORD STDMETHODCALLTYPE GetLOD() override { return m_lod; }
    DWORD STDMETHODCALLTYPE GetLevelCount() override { return m_levelCount; }

    HRESULT STDMETHODCALLTYPE GetLevelDesc(UINT Level, D3DSURFACE_DESC* pDesc) override {
        if (!pDesc || Level >= m_levelCount) return D3DERR_INVALIDCALL;
        return m_faces[0][Level]->GetDesc(pDesc);
    }
    HRESULT STDMETHODCALLTYPE GetCubeMapSurface(D3DCUBEMAP_FACES FaceType, UINT Level, IDirect3DSurface8** ppCubeMapSurface) override {
        UINT f = static_cast<UINT>(FaceType);
        if (!ppCubeMapSurface || f >= 6 || Level >= m_levelCount) return D3DERR_INVALIDCALL;
        m_faces[f][Level]->AddRef();
        *ppCubeMapSurface = m_faces[f][Level];
        return D3D_OK;
    }
    HRESULT STDMETHODCALLTYPE LockRect(D3DCUBEMAP_FACES FaceType, UINT Level, D3DLOCKED_RECT* pLockedRect, CONST RECT* pRect, DWORD Flags) override {
        UINT f = static_cast<UINT>(FaceType);
        if (f >= 6 || Level >= m_levelCount) return D3DERR_INVALIDCALL;
        return m_faces[f][Level]->LockRect(pLockedRect, pRect, Flags);
    }
    HRESULT STDMETHODCALLTYPE UnlockRect(D3DCUBEMAP_FACES FaceType, UINT Level) override {
        UINT f = static_cast<UINT>(FaceType);
        if (f >= 6 || Level >= m_levelCount) return D3DERR_INVALIDCALL;
        return m_faces[f][Level]->UnlockRect();
    }
    HRESULT STDMETHODCALLTYPE AddDirtyRect(D3DCUBEMAP_FACES, CONST RECT*) override {
        m_anyDirty = true;
        return D3D_OK;
    }

    void MarkDirty() { m_anyDirty = true; }

    GLuint SyncToGL() {
        if (!IsGLActive()) return 0;
        bool created = false;
        if (m_glTex == 0) {
            glGenTextures(1, &m_glTex);
            created = true;
            m_anyDirty = true;
        }
        if (m_anyDirty) {
            glBindTexture(GL_TEXTURE_CUBE_MAP, m_glTex);
            glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_BASE_LEVEL, 0);
            glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAX_LEVEL, static_cast<GLint>(m_levelCount > 0 ? m_levelCount - 1 : 0));
            for (UINT f = 0; f < 6; ++f) {
                GLenum faceTarget = GL_TEXTURE_CUBE_MAP_POSITIVE_X + f;
                for (UINT i = 0; i < m_levelCount; ++i) {
                    if (created || m_faces[f][i]->IsDirty()) {
                        Upload2DMipToGL(faceTarget, static_cast<GLint>(i), m_faces[f][i]);
                        m_faces[f][i]->ClearDirty();
                        ++g_statTextureUploads;
                    }
                }
            }
            m_anyDirty = false;
        }
        return m_glTex;
    }

private:
    std::atomic<ULONG> m_refCount{1};
    GL3Device* m_device = nullptr;
    UINT m_levelCount = 0;
    DWORD m_priority = 0;
    DWORD m_lod = 0;
    std::array<std::vector<GL3Surface*>, 6> m_faces;
    GLuint m_glTex = 0;
    bool m_anyDirty = true;
};

void GL3Surface::NotifyOwnerDirty() {
    if (m_ownerTexture) m_ownerTexture->MarkDirty();
    if (m_ownerCube) m_ownerCube->MarkDirty();
}

// =============================================================================
// GL3VolumeTexture
// =============================================================================

class GL3VolumeTexture final : public IDirect3DVolumeTexture8 {
public:
    GL3VolumeTexture(GL3Device* dev, UINT w, UINT h, UINT d, UINT levels, DWORD usage, D3DFORMAT format, D3DPOOL pool)
        : m_device(dev) {
        UINT actualLevels = (levels == 0) ? ComputeMipCount(w, h, d) : levels;
        m_levels.reserve(actualLevels);
        for (UINT i = 0; i < actualLevels; ++i) {
            m_levels.push_back(new GL3Volume(dev, MipDim(w, i), MipDim(h, i), MipDim(d, i), format, usage, pool));
        }
    }

    ~GL3VolumeTexture() override {
        for (auto* v : m_levels) v->Release();
        if (m_glTex != 0 && IsGLActive()) {
            glDeleteTextures(1, &m_glTex);
            m_glTex = 0;
        }
    }

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID, void** ppvObj) override {
        if (!ppvObj) return E_INVALIDARG;
        *ppvObj = this;
        AddRef();
        return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++m_refCount; }
    ULONG STDMETHODCALLTYPE Release() override {
        ULONG r = --m_refCount;
        if (r == 0) delete this;
        return r;
    }
    HRESULT STDMETHODCALLTYPE GetDevice(IDirect3DDevice8** ppDevice) override;
    HRESULT STDMETHODCALLTYPE SetPrivateData(REFIID, CONST void*, DWORD, DWORD) override { return D3D_OK; }
    HRESULT STDMETHODCALLTYPE GetPrivateData(REFIID, void*, DWORD*) override { return D3DERR_NOTFOUND; }
    HRESULT STDMETHODCALLTYPE FreePrivateData(REFIID) override { return D3D_OK; }
    DWORD STDMETHODCALLTYPE SetPriority(DWORD p) override { DWORD old = m_priority; m_priority = p; return old; }
    DWORD STDMETHODCALLTYPE GetPriority() override { return m_priority; }
    void STDMETHODCALLTYPE PreLoad() override { SyncToGL(); }
    D3DRESOURCETYPE STDMETHODCALLTYPE GetType() override { return D3DRTYPE_VOLUMETEXTURE; }
    DWORD STDMETHODCALLTYPE SetLOD(DWORD l) override { DWORD old = m_lod; m_lod = l; return old; }
    DWORD STDMETHODCALLTYPE GetLOD() override { return m_lod; }
    DWORD STDMETHODCALLTYPE GetLevelCount() override { return static_cast<DWORD>(m_levels.size()); }

    HRESULT STDMETHODCALLTYPE GetLevelDesc(UINT Level, D3DVOLUME_DESC* pDesc) override {
        if (!pDesc || Level >= m_levels.size()) return D3DERR_INVALIDCALL;
        return m_levels[Level]->GetDesc(pDesc);
    }
    HRESULT STDMETHODCALLTYPE GetVolumeLevel(UINT Level, IDirect3DVolume8** ppVolumeLevel) override {
        if (!ppVolumeLevel || Level >= m_levels.size()) return D3DERR_INVALIDCALL;
        m_levels[Level]->AddRef();
        *ppVolumeLevel = m_levels[Level];
        return D3D_OK;
    }
    HRESULT STDMETHODCALLTYPE LockBox(UINT Level, D3DLOCKED_BOX* pLockedVolume, CONST D3DBOX* pBox, DWORD Flags) override {
        if (Level >= m_levels.size()) return D3DERR_INVALIDCALL;
        return m_levels[Level]->LockBox(pLockedVolume, pBox, Flags);
    }
    HRESULT STDMETHODCALLTYPE UnlockBox(UINT Level) override {
        if (Level >= m_levels.size()) return D3DERR_INVALIDCALL;
        return m_levels[Level]->UnlockBox();
    }
    HRESULT STDMETHODCALLTYPE AddDirtyBox(CONST D3DBOX*) override { return D3D_OK; }

    GLuint SyncToGL() {
        if (!IsGLActive()) return 0;
        bool created = false;
        if (m_glTex == 0) {
            glGenTextures(1, &m_glTex);
            created = true;
        }
        bool needUpload = created;
        for (auto* v : m_levels) {
            if (v->IsDirty()) { needUpload = true; break; }
        }
        if (needUpload) {
            glBindTexture(GL_TEXTURE_3D, m_glTex);
            glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
            for (UINT i = 0; i < m_levels.size(); ++i) {
                if (created || m_levels[i]->IsDirty()) {
                    const D3DVOLUME_DESC& d = m_levels[i]->Desc();
                    if (d.Format == D3DFMT_A8R8G8B8) {
                        glTexImage3D(GL_TEXTURE_3D, static_cast<GLint>(i), GL_RGBA8,
                                     static_cast<GLsizei>(d.Width), static_cast<GLsizei>(d.Height),
                                     static_cast<GLsizei>(d.Depth), 0, GL_BGRA, GL_UNSIGNED_BYTE,
                                     m_levels[i]->Data());
                    } else {
                        std::vector<RGBA8> slice;
                        UINT sliceBytes = SurfaceSizeFmt(d.Format, d.Width, d.Height);
                        UINT pitch = RowPitchFmt(d.Format, d.Width);
                        std::vector<RGBA8> volRgba;
                        volRgba.reserve(static_cast<size_t>(d.Width) * d.Height * d.Depth);
                        for (UINT z = 0; z < d.Depth; ++z) {
                            DecodeSurfaceToRGBA8(m_levels[i]->Data() + static_cast<size_t>(z) * sliceBytes,
                                                 d.Width, d.Height, pitch, d.Format, slice);
                            volRgba.insert(volRgba.end(), slice.begin(), slice.end());
                        }
                        glTexImage3D(GL_TEXTURE_3D, static_cast<GLint>(i), GL_RGBA8,
                                     static_cast<GLsizei>(d.Width), static_cast<GLsizei>(d.Height),
                                     static_cast<GLsizei>(d.Depth), 0, GL_RGBA, GL_UNSIGNED_BYTE,
                                     volRgba.data());
                    }
                    m_levels[i]->ClearDirty();
                    ++g_statTextureUploads;
                }
            }
        }
        return m_glTex;
    }

private:
    std::atomic<ULONG> m_refCount{1};
    GL3Device* m_device = nullptr;
    DWORD m_priority = 0;
    DWORD m_lod = 0;
    std::vector<GL3Volume*> m_levels;
    GLuint m_glTex = 0;
};

// =============================================================================
// GL3VertexBuffer & GL3IndexBuffer
// =============================================================================

class GL3VertexBuffer final : public IDirect3DVertexBuffer8 {
public:
    GL3VertexBuffer(GL3Device* dev, UINT length, DWORD usage, DWORD fvf, D3DPOOL pool)
        : m_device(dev) {
        m_desc.Format = D3DFMT_VERTEXDATA;
        m_desc.Type = D3DRTYPE_VERTEXBUFFER;
        m_desc.Usage = usage;
        m_desc.Pool = pool;
        m_desc.Size = length;
        m_desc.FVF = fvf;
        m_data.resize(length, 0);
        m_dirtyBegin = 0;
        m_dirtyEnd = length;
    }

    ~GL3VertexBuffer() override {
        if (m_glBuffer != 0 && IsGLActive()) {
            glDeleteBuffers(1, &m_glBuffer);
            m_glBuffer = 0;
        }
    }

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID, void** ppvObj) override {
        if (!ppvObj) return E_INVALIDARG;
        *ppvObj = this;
        AddRef();
        return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++m_refCount; }
    ULONG STDMETHODCALLTYPE Release() override {
        ULONG r = --m_refCount;
        if (r == 0) delete this;
        return r;
    }
    HRESULT STDMETHODCALLTYPE GetDevice(IDirect3DDevice8** ppDevice) override;
    HRESULT STDMETHODCALLTYPE SetPrivateData(REFIID, CONST void*, DWORD, DWORD) override { return D3D_OK; }
    HRESULT STDMETHODCALLTYPE GetPrivateData(REFIID, void*, DWORD*) override { return D3DERR_NOTFOUND; }
    HRESULT STDMETHODCALLTYPE FreePrivateData(REFIID) override { return D3D_OK; }
    DWORD STDMETHODCALLTYPE SetPriority(DWORD p) override { DWORD old = m_priority; m_priority = p; return old; }
    DWORD STDMETHODCALLTYPE GetPriority() override { return m_priority; }
    void STDMETHODCALLTYPE PreLoad() override { SyncToGL(); }
    D3DRESOURCETYPE STDMETHODCALLTYPE GetType() override { return D3DRTYPE_VERTEXBUFFER; }

    HRESULT STDMETHODCALLTYPE Lock(UINT OffsetToLock, UINT SizeToLock, BYTE** ppbData, DWORD Flags) override {
        if (!ppbData) return D3DERR_INVALIDCALL;
        if (OffsetToLock > m_data.size()) return D3DERR_INVALIDCALL;
        UINT lockSize = (SizeToLock == 0) ? static_cast<UINT>(m_data.size() - OffsetToLock) : SizeToLock;
        if (OffsetToLock + lockSize > m_data.size()) return D3DERR_INVALIDCALL;

        m_lockOffset = OffsetToLock;
        m_lockSize = lockSize;
        m_lockReadOnly = (Flags & D3DLOCK_READONLY) != 0;
        *ppbData = m_data.empty() ? nullptr : (m_data.data() + OffsetToLock);
        return D3D_OK;
    }
    HRESULT STDMETHODCALLTYPE Unlock() override {
        if (!m_lockReadOnly && m_lockSize > 0) {
            if (m_dirtyEnd == 0) {
                m_dirtyBegin = m_lockOffset;
                m_dirtyEnd = m_lockOffset + m_lockSize;
            } else {
                m_dirtyBegin = std::min(m_dirtyBegin, m_lockOffset);
                m_dirtyEnd = std::max(m_dirtyEnd, m_lockOffset + m_lockSize);
            }
        }
        m_lockSize = 0;
        m_lockReadOnly = false;
        return D3D_OK;
    }
    HRESULT STDMETHODCALLTYPE GetDesc(D3DVERTEXBUFFER_DESC* pDesc) override {
        if (!pDesc) return D3DERR_INVALIDCALL;
        *pDesc = m_desc;
        return D3D_OK;
    }

    const uint8_t* Data() const { return m_data.data(); }
    size_t Size() const { return m_data.size(); }
    DWORD FVF() const { return m_desc.FVF; }

    GLuint SyncToGL() {
        if (!IsGLActive()) return 0;
        GLenum usage = (m_desc.Usage & D3DUSAGE_DYNAMIC) ? GL_DYNAMIC_DRAW : GL_STATIC_DRAW;
        if (m_glBuffer == 0) {
            glGenBuffers(1, &m_glBuffer);
            glBindBuffer(GL_ARRAY_BUFFER, m_glBuffer);
            glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(m_data.size()),
                         m_data.empty() ? nullptr : m_data.data(), usage);
            m_dirtyBegin = 0;
            m_dirtyEnd = 0;
            ++g_statBufferUploads;
        } else if (m_dirtyEnd > m_dirtyBegin && m_dirtyEnd <= m_data.size()) {
            glBindBuffer(GL_ARRAY_BUFFER, m_glBuffer);
            glBufferSubData(GL_ARRAY_BUFFER, static_cast<GLintptr>(m_dirtyBegin),
                            static_cast<GLsizeiptr>(m_dirtyEnd - m_dirtyBegin),
                            m_data.data() + m_dirtyBegin);
            m_dirtyBegin = 0;
            m_dirtyEnd = 0;
            ++g_statBufferUploads;
        }
        return m_glBuffer;
    }

private:
    std::atomic<ULONG> m_refCount{1};
    GL3Device* m_device = nullptr;
    D3DVERTEXBUFFER_DESC m_desc{};
    DWORD m_priority = 0;
    std::vector<uint8_t> m_data;
    UINT m_lockOffset = 0;
    UINT m_lockSize = 0;
    bool m_lockReadOnly = false;
    UINT m_dirtyBegin = 0;
    UINT m_dirtyEnd = 0;
    GLuint m_glBuffer = 0;
};

class GL3IndexBuffer final : public IDirect3DIndexBuffer8 {
public:
    GL3IndexBuffer(GL3Device* dev, UINT length, DWORD usage, D3DFORMAT format, D3DPOOL pool)
        : m_device(dev) {
        m_desc.Format = (format == D3DFMT_INDEX32) ? D3DFMT_INDEX32 : D3DFMT_INDEX16;
        m_desc.Type = D3DRTYPE_INDEXBUFFER;
        m_desc.Usage = usage;
        m_desc.Pool = pool;
        m_desc.Size = length;
        m_data.resize(length, 0);
        m_dirtyBegin = 0;
        m_dirtyEnd = length;
    }

    ~GL3IndexBuffer() override {
        if (m_glBuffer != 0 && IsGLActive()) {
            glDeleteBuffers(1, &m_glBuffer);
            m_glBuffer = 0;
        }
    }

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID, void** ppvObj) override {
        if (!ppvObj) return E_INVALIDARG;
        *ppvObj = this;
        AddRef();
        return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++m_refCount; }
    ULONG STDMETHODCALLTYPE Release() override {
        ULONG r = --m_refCount;
        if (r == 0) delete this;
        return r;
    }
    HRESULT STDMETHODCALLTYPE GetDevice(IDirect3DDevice8** ppDevice) override;
    HRESULT STDMETHODCALLTYPE SetPrivateData(REFIID, CONST void*, DWORD, DWORD) override { return D3D_OK; }
    HRESULT STDMETHODCALLTYPE GetPrivateData(REFIID, void*, DWORD*) override { return D3DERR_NOTFOUND; }
    HRESULT STDMETHODCALLTYPE FreePrivateData(REFIID) override { return D3D_OK; }
    DWORD STDMETHODCALLTYPE SetPriority(DWORD p) override { DWORD old = m_priority; m_priority = p; return old; }
    DWORD STDMETHODCALLTYPE GetPriority() override { return m_priority; }
    void STDMETHODCALLTYPE PreLoad() override { SyncToGL(); }
    D3DRESOURCETYPE STDMETHODCALLTYPE GetType() override { return D3DRTYPE_INDEXBUFFER; }

    HRESULT STDMETHODCALLTYPE Lock(UINT OffsetToLock, UINT SizeToLock, BYTE** ppbData, DWORD Flags) override {
        if (!ppbData) return D3DERR_INVALIDCALL;
        if (OffsetToLock > m_data.size()) return D3DERR_INVALIDCALL;
        UINT lockSize = (SizeToLock == 0) ? static_cast<UINT>(m_data.size() - OffsetToLock) : SizeToLock;
        if (OffsetToLock + lockSize > m_data.size()) return D3DERR_INVALIDCALL;

        m_lockOffset = OffsetToLock;
        m_lockSize = lockSize;
        m_lockReadOnly = (Flags & D3DLOCK_READONLY) != 0;
        *ppbData = m_data.empty() ? nullptr : (m_data.data() + OffsetToLock);
        return D3D_OK;
    }
    HRESULT STDMETHODCALLTYPE Unlock() override {
        if (!m_lockReadOnly && m_lockSize > 0) {
            if (m_dirtyEnd == 0) {
                m_dirtyBegin = m_lockOffset;
                m_dirtyEnd = m_lockOffset + m_lockSize;
            } else {
                m_dirtyBegin = std::min(m_dirtyBegin, m_lockOffset);
                m_dirtyEnd = std::max(m_dirtyEnd, m_lockOffset + m_lockSize);
            }
        }
        m_lockSize = 0;
        m_lockReadOnly = false;
        return D3D_OK;
    }
    HRESULT STDMETHODCALLTYPE GetDesc(D3DINDEXBUFFER_DESC* pDesc) override {
        if (!pDesc) return D3DERR_INVALIDCALL;
        *pDesc = m_desc;
        return D3D_OK;
    }

    D3DFORMAT Format() const { return m_desc.Format; }
    size_t Size() const { return m_data.size(); }

    GLuint SyncToGL() {
        if (!IsGLActive()) return 0;
        GLenum usage = (m_desc.Usage & D3DUSAGE_DYNAMIC) ? GL_DYNAMIC_DRAW : GL_STATIC_DRAW;
        if (m_glBuffer == 0) {
            glGenBuffers(1, &m_glBuffer);
            glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m_glBuffer);
            glBufferData(GL_ELEMENT_ARRAY_BUFFER, static_cast<GLsizeiptr>(m_data.size()),
                         m_data.empty() ? nullptr : m_data.data(), usage);
            m_dirtyBegin = 0;
            m_dirtyEnd = 0;
            ++g_statBufferUploads;
        } else if (m_dirtyEnd > m_dirtyBegin && m_dirtyEnd <= m_data.size()) {
            glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m_glBuffer);
            glBufferSubData(GL_ELEMENT_ARRAY_BUFFER, static_cast<GLintptr>(m_dirtyBegin),
                            static_cast<GLsizeiptr>(m_dirtyEnd - m_dirtyBegin),
                            m_data.data() + m_dirtyBegin);
            m_dirtyBegin = 0;
            m_dirtyEnd = 0;
            ++g_statBufferUploads;
        }
        return m_glBuffer;
    }

private:
    std::atomic<ULONG> m_refCount{1};
    GL3Device* m_device = nullptr;
    D3DINDEXBUFFER_DESC m_desc{};
    DWORD m_priority = 0;
    std::vector<uint8_t> m_data;
    UINT m_lockOffset = 0;
    UINT m_lockSize = 0;
    bool m_lockReadOnly = false;
    UINT m_dirtyBegin = 0;
    UINT m_dirtyEnd = 0;
    GLuint m_glBuffer = 0;
};

// =============================================================================
// GL3SwapChain
// =============================================================================

class GL3SwapChain final : public IDirect3DSwapChain8 {
public:
    GL3SwapChain(GL3Device* dev, UINT width, UINT height, D3DFORMAT format) {
        m_backBuffer = new GL3Surface(dev, width, height, format, D3DUSAGE_RENDERTARGET, D3DPOOL_DEFAULT);
    }
    ~GL3SwapChain() override {
        if (m_backBuffer) m_backBuffer->Release();
    }

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID, void** ppvObj) override {
        if (!ppvObj) return E_INVALIDARG;
        *ppvObj = this;
        AddRef();
        return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++m_refCount; }
    ULONG STDMETHODCALLTYPE Release() override {
        ULONG r = --m_refCount;
        if (r == 0) delete this;
        return r;
    }
    HRESULT STDMETHODCALLTYPE Present(CONST RECT*, CONST RECT*, HWND, CONST RGNDATA*) override {
        ++g_statPresents;
        GL3SwapBuffersCallback cb = nullptr;
        void* ud = nullptr;
        {
            std::lock_guard<std::mutex> lock(g_backendMutex);
            cb = g_swapCallback;
            ud = g_swapUserData;
        }
        if (cb) cb(ud);
        return D3D_OK;
    }
    HRESULT STDMETHODCALLTYPE GetBackBuffer(UINT BackBuffer, D3DBACKBUFFER_TYPE, IDirect3DSurface8** ppBackBuffer) override {
        if (!ppBackBuffer || BackBuffer != 0) return D3DERR_INVALIDCALL;
        m_backBuffer->AddRef();
        *ppBackBuffer = m_backBuffer;
        return D3D_OK;
    }

private:
    std::atomic<ULONG> m_refCount{1};
    GL3Surface* m_backBuffer = nullptr;
};

// =============================================================================
// GL3Device (Full IDirect3DDevice8 Backing Implementation)
// =============================================================================

void FillModernCaps(D3DCAPS8* caps, UINT adapter, D3DDEVTYPE devType) {
    std::memset(caps, 0, sizeof(*caps));
    caps->DeviceType = devType;
    caps->AdapterOrdinal = adapter;

    caps->Caps = D3DCAPS_READ_SCANLINE;
    caps->Caps2 = D3DCAPS2_FULLSCREENGAMMA | D3DCAPS2_CANRENDERWINDOWED |
                  D3DCAPS2_CANCALIBRATEGAMMA | D3DCAPS2_DYNAMICTEXTURES;
    caps->Caps3 = D3DCAPS3_ALPHA_FULLSCREEN_FLIP_OR_DISCARD;
    caps->PresentationIntervals = D3DPRESENT_INTERVAL_DEFAULT | D3DPRESENT_INTERVAL_ONE |
                                  D3DPRESENT_INTERVAL_TWO | D3DPRESENT_INTERVAL_IMMEDIATE;
    caps->CursorCaps = D3DCURSORCAPS_COLOR;

    caps->DevCaps = D3DDEVCAPS_EXECUTESYSTEMMEMORY | D3DDEVCAPS_EXECUTEVIDEOMEMORY |
                    D3DDEVCAPS_TLVERTEXSYSTEMMEMORY | D3DDEVCAPS_TLVERTEXVIDEOMEMORY |
                    D3DDEVCAPS_TEXTURESYSTEMMEMORY | D3DDEVCAPS_TEXTUREVIDEOMEMORY |
                    D3DDEVCAPS_DRAWPRIMTLVERTEX | D3DDEVCAPS_CANRENDERAFTERFLIP |
                    D3DDEVCAPS_DRAWPRIMITIVES2 | D3DDEVCAPS_DRAWPRIMITIVES2EX |
                    D3DDEVCAPS_HWTRANSFORMANDLIGHT | D3DDEVCAPS_HWRASTERIZATION |
                    D3DDEVCAPS_PUREDEVICE;

    caps->PrimitiveMiscCaps = D3DPMISCCAPS_MASKZ | D3DPMISCCAPS_CULLNONE | D3DPMISCCAPS_CULLCW |
                              D3DPMISCCAPS_CULLCCW | D3DPMISCCAPS_COLORWRITEENABLE |
                              D3DPMISCCAPS_CLIPTLVERTS | D3DPMISCCAPS_TSSARGTEMP |
                              D3DPMISCCAPS_BLENDOP;

    caps->RasterCaps = D3DPRASTERCAPS_DITHER | D3DPRASTERCAPS_ZTEST | D3DPRASTERCAPS_FOGVERTEX |
                       D3DPRASTERCAPS_FOGTABLE | D3DPRASTERCAPS_MIPMAPLODBIAS |
                       D3DPRASTERCAPS_ZBIAS | D3DPRASTERCAPS_FOGRANGE |
                       D3DPRASTERCAPS_ANISOTROPY | D3DPRASTERCAPS_ZFOG |
                       D3DPRASTERCAPS_COLORPERSPECTIVE;

    caps->ZCmpCaps = D3DPCMPCAPS_NEVER | D3DPCMPCAPS_LESS | D3DPCMPCAPS_EQUAL |
                     D3DPCMPCAPS_LESSEQUAL | D3DPCMPCAPS_GREATER | D3DPCMPCAPS_NOTEQUAL |
                     D3DPCMPCAPS_GREATEREQUAL | D3DPCMPCAPS_ALWAYS;
    caps->AlphaCmpCaps = caps->ZCmpCaps;

    caps->SrcBlendCaps = D3DPBLENDCAPS_ZERO | D3DPBLENDCAPS_ONE | D3DPBLENDCAPS_SRCCOLOR |
                         D3DPBLENDCAPS_INVSRCCOLOR | D3DPBLENDCAPS_SRCALPHA |
                         D3DPBLENDCAPS_INVSRCALPHA | D3DPBLENDCAPS_DESTALPHA |
                         D3DPBLENDCAPS_INVDESTALPHA | D3DPBLENDCAPS_DESTCOLOR |
                         D3DPBLENDCAPS_INVDESTCOLOR | D3DPBLENDCAPS_SRCALPHASAT |
                         D3DPBLENDCAPS_BOTHSRCALPHA | D3DPBLENDCAPS_BOTHINVSRCALPHA;
    caps->DestBlendCaps = caps->SrcBlendCaps;

    caps->ShadeCaps = D3DPSHADECAPS_COLORGOURAUDRGB | D3DPSHADECAPS_SPECULARGOURAUDRGB |
                      D3DPSHADECAPS_ALPHAGOURAUDBLEND | D3DPSHADECAPS_FOGGOURAUD;

    caps->TextureCaps = D3DPTEXTURECAPS_PERSPECTIVE | D3DPTEXTURECAPS_ALPHA |
                        D3DPTEXTURECAPS_TEXREPEATNOTSCALEDBYSIZE | D3DPTEXTURECAPS_PROJECTED |
                        D3DPTEXTURECAPS_CUBEMAP | D3DPTEXTURECAPS_VOLUMEMAP |
                        D3DPTEXTURECAPS_MIPMAP | D3DPTEXTURECAPS_MIPCUBEMAP |
                        D3DPTEXTURECAPS_MIPVOLUMEMAP;

    caps->TextureFilterCaps = D3DPTFILTERCAPS_MINFPOINT | D3DPTFILTERCAPS_MINFLINEAR |
                              D3DPTFILTERCAPS_MINFANISOTROPIC | D3DPTFILTERCAPS_MIPFPOINT |
                              D3DPTFILTERCAPS_MIPFLINEAR | D3DPTFILTERCAPS_MAGFPOINT |
                              D3DPTFILTERCAPS_MAGFLINEAR | D3DPTFILTERCAPS_MAGFANISOTROPIC;
    caps->CubeTextureFilterCaps = caps->TextureFilterCaps;
    caps->VolumeTextureFilterCaps = caps->TextureFilterCaps;

    caps->TextureAddressCaps = D3DPTADDRESSCAPS_WRAP | D3DPTADDRESSCAPS_MIRROR |
                               D3DPTADDRESSCAPS_CLAMP | D3DPTADDRESSCAPS_BORDER |
                               D3DPTADDRESSCAPS_INDEPENDENTUV | D3DPTADDRESSCAPS_MIRRORONCE;
    caps->VolumeTextureAddressCaps = caps->TextureAddressCaps;

    GLint maxTex = 4096;
    if (IsGLActive()) {
        glGetIntegerv(GL_MAX_TEXTURE_SIZE, &maxTex);
        if (maxTex < 4096) maxTex = 4096;
    }
    caps->MaxTextureWidth = static_cast<DWORD>(maxTex);
    caps->MaxTextureHeight = static_cast<DWORD>(maxTex);
    caps->MaxVolumeExtent = 2048;
    caps->MaxTextureRepeat = 8192;
    caps->MaxTextureAspectRatio = static_cast<DWORD>(maxTex);
    caps->MaxAnisotropy = std::max<DWORD>(1u, g_config.maxAnisotropy);
    caps->MaxVertexW = 1e10f;

    caps->StencilCaps = D3DSTENCILCAPS_KEEP | D3DSTENCILCAPS_ZERO | D3DSTENCILCAPS_REPLACE |
                        D3DSTENCILCAPS_INCRSAT | D3DSTENCILCAPS_DECRSAT | D3DSTENCILCAPS_INVERT |
                        D3DSTENCILCAPS_INCR | D3DSTENCILCAPS_DECR;
    caps->FVFCaps = 8 | D3DFVFCAPS_PSIZE;

    caps->TextureOpCaps = D3DTEXOPCAPS_DISABLE | D3DTEXOPCAPS_SELECTARG1 | D3DTEXOPCAPS_SELECTARG2 |
                          D3DTEXOPCAPS_MODULATE | D3DTEXOPCAPS_MODULATE2X | D3DTEXOPCAPS_MODULATE4X |
                          D3DTEXOPCAPS_ADD | D3DTEXOPCAPS_ADDSIGNED | D3DTEXOPCAPS_ADDSIGNED2X |
                          D3DTEXOPCAPS_SUBTRACT | D3DTEXOPCAPS_ADDSMOOTH |
                          D3DTEXOPCAPS_BLENDDIFFUSEALPHA | D3DTEXOPCAPS_BLENDTEXTUREALPHA |
                          D3DTEXOPCAPS_BLENDFACTORALPHA | D3DTEXOPCAPS_BLENDCURRENTALPHA |
                          D3DTEXOPCAPS_MODULATEALPHA_ADDCOLOR | D3DTEXOPCAPS_MODULATECOLOR_ADDALPHA |
                          D3DTEXOPCAPS_BUMPENVMAP | D3DTEXOPCAPS_BUMPENVMAPLUMINANCE |
                          D3DTEXOPCAPS_DOTPRODUCT3 | D3DTEXOPCAPS_MULTIPLYADD | D3DTEXOPCAPS_LERP;

    caps->MaxTextureBlendStages = 8;
    caps->MaxSimultaneousTextures = 8;

    caps->VertexProcessingCaps = D3DVTXPCAPS_TEXGEN | D3DVTXPCAPS_MATERIALSOURCE7 |
                                 D3DVTXPCAPS_DIRECTIONALLIGHTS | D3DVTXPCAPS_POSITIONALLIGHTS |
                                 D3DVTXPCAPS_LOCALVIEWER;
    caps->MaxActiveLights = 8;
    caps->MaxUserClipPlanes = 6;
    caps->MaxVertexBlendMatrices = 4;
    caps->MaxVertexBlendMatrixIndex = 255;

    caps->MaxPointSize = 64.0f;
    caps->MaxPrimitiveCount = 1048575;
    caps->MaxVertexIndex = 1048575;
    caps->MaxStreams = 16;
    caps->MaxStreamStride = 256;

    caps->VertexShaderVersion = D3DVS_VERSION(1, 1);
    caps->MaxVertexShaderConst = 96;
    caps->PixelShaderVersion = D3DPS_VERSION(2, 0);
    caps->MaxPixelShaderValue = 16.0f;
}

class GL3Device final : public IDirect3DDevice8 {
public:
    GL3Device(IDirect3D8* d3d, UINT adapter, D3DDEVTYPE devType, HWND focusWindow,
              DWORD behaviorFlags, const D3DPRESENT_PARAMETERS& pp)
        : m_d3d(d3d), m_pp(pp) {
        if (m_d3d) m_d3d->AddRef();
        m_creationParams.AdapterOrdinal = adapter;
        m_creationParams.DeviceType = devType;
        m_creationParams.hFocusWindow = focusWindow;
        m_creationParams.BehaviorFlags = behaviorFlags;

        UINT w = pp.BackBufferWidth ? pp.BackBufferWidth : 800;
        UINT h = pp.BackBufferHeight ? pp.BackBufferHeight : 600;
        D3DFORMAT colorFmt = (pp.BackBufferFormat != D3DFMT_UNKNOWN) ? pp.BackBufferFormat : D3DFMT_X8R8G8B8;
        D3DFORMAT depthFmt = (pp.AutoDepthStencilFormat != D3DFMT_UNKNOWN) ? pp.AutoDepthStencilFormat : D3DFMT_D24S8;

        m_defaultRT = new GL3Surface(this, w, h, colorFmt, D3DUSAGE_RENDERTARGET, D3DPOOL_DEFAULT, pp.MultiSampleType);
        m_defaultDS = new GL3Surface(this, w, h, depthFmt, D3DUSAGE_DEPTHSTENCIL, D3DPOOL_DEFAULT, pp.MultiSampleType);
        m_currentRT = m_defaultRT;
        m_currentRT->AddRef();
        m_currentDS = m_defaultDS;
        m_currentDS->AddRef();

        m_viewport = {0, 0, w, h, 0.0f, 1.0f};
        InitDefaultStates();
    }

    ~GL3Device() override {
        for (auto*& tex : m_textures) {
            if (tex) { tex->Release(); tex = nullptr; }
        }
        for (auto& st : m_streams) {
            if (st.vb) { st.vb->Release(); st.vb = nullptr; }
        }
        if (m_indexBuffer) { m_indexBuffer->Release(); m_indexBuffer = nullptr; }
        if (m_currentRT) { m_currentRT->Release(); m_currentRT = nullptr; }
        if (m_currentDS) { m_currentDS->Release(); m_currentDS = nullptr; }
        if (m_defaultRT) { m_defaultRT->Release(); m_defaultRT = nullptr; }
        if (m_defaultDS) { m_defaultDS->Release(); m_defaultDS = nullptr; }
        if (m_d3d) { m_d3d->Release(); m_d3d = nullptr; }

        if (IsGLActive()) {
            if (m_upVBO) glDeleteBuffers(1, &m_upVBO);
            if (m_upEBO) glDeleteBuffers(1, &m_upEBO);
            if (m_vao) glDeleteVertexArrays(1, &m_vao);
            if (m_fbo) glDeleteFramebuffers(1, &m_fbo);
            if (m_program) glDeleteProgram(m_program);
        }
    }

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID, void** ppvObj) override {
        if (!ppvObj) return E_INVALIDARG;
        *ppvObj = this;
        AddRef();
        return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++m_refCount; }
    ULONG STDMETHODCALLTYPE Release() override {
        ULONG r = --m_refCount;
        if (r == 0) delete this;
        return r;
    }

    HRESULT STDMETHODCALLTYPE TestCooperativeLevel() override { return D3D_OK; }
    UINT STDMETHODCALLTYPE GetAvailableTextureMem() override { return 512u * 1024u * 1024u; }
    HRESULT STDMETHODCALLTYPE ResourceManagerDiscardBytes(DWORD) override { return D3D_OK; }
    HRESULT STDMETHODCALLTYPE GetDirect3D(IDirect3D8** ppD3D8) override {
        if (!ppD3D8) return D3DERR_INVALIDCALL;
        if (m_d3d) m_d3d->AddRef();
        *ppD3D8 = m_d3d;
        return D3D_OK;
    }
    HRESULT STDMETHODCALLTYPE GetDeviceCaps(D3DCAPS8* pCaps) override {
        if (!pCaps) return D3DERR_INVALIDCALL;
        FillModernCaps(pCaps, m_creationParams.AdapterOrdinal, m_creationParams.DeviceType);
        return D3D_OK;
    }
    HRESULT STDMETHODCALLTYPE GetDisplayMode(D3DDISPLAYMODE* pMode) override {
        if (!pMode) return D3DERR_INVALIDCALL;
        pMode->Width = m_pp.BackBufferWidth ? m_pp.BackBufferWidth : g_desktopMode.Width;
        pMode->Height = m_pp.BackBufferHeight ? m_pp.BackBufferHeight : g_desktopMode.Height;
        pMode->RefreshRate = m_pp.FullScreen_RefreshRateInHz ? m_pp.FullScreen_RefreshRateInHz : g_desktopMode.RefreshRate;
        pMode->Format = (m_pp.BackBufferFormat != D3DFMT_UNKNOWN) ? m_pp.BackBufferFormat : D3DFMT_X8R8G8B8;
        return D3D_OK;
    }
    HRESULT STDMETHODCALLTYPE GetCreationParameters(D3DDEVICE_CREATION_PARAMETERS* pParameters) override {
        if (!pParameters) return D3DERR_INVALIDCALL;
        *pParameters = m_creationParams;
        return D3D_OK;
    }
    HRESULT STDMETHODCALLTYPE SetCursorProperties(UINT, UINT, IDirect3DSurface8*) override { return D3D_OK; }
    void STDMETHODCALLTYPE SetCursorPosition(INT, INT, DWORD) override {}
    BOOL STDMETHODCALLTYPE ShowCursor(BOOL bShow) override {
        BOOL old = m_cursorVisible;
        m_cursorVisible = bShow;
        return old;
    }
    HRESULT STDMETHODCALLTYPE CreateAdditionalSwapChain(D3DPRESENT_PARAMETERS* pPP, IDirect3DSwapChain8** pSwapChain) override {
        if (!pPP || !pSwapChain) return D3DERR_INVALIDCALL;
        UINT w = pPP->BackBufferWidth ? pPP->BackBufferWidth : m_pp.BackBufferWidth;
        UINT h = pPP->BackBufferHeight ? pPP->BackBufferHeight : m_pp.BackBufferHeight;
        D3DFORMAT fmt = (pPP->BackBufferFormat != D3DFMT_UNKNOWN) ? pPP->BackBufferFormat : D3DFMT_X8R8G8B8;
        *pSwapChain = new GL3SwapChain(this, w, h, fmt);
        return D3D_OK;
    }
    HRESULT STDMETHODCALLTYPE Reset(D3DPRESENT_PARAMETERS* pPP) override {
        if (!pPP) return D3DERR_INVALIDCALL;
        m_pp = *pPP;
        UINT w = m_pp.BackBufferWidth ? m_pp.BackBufferWidth : 800;
        UINT h = m_pp.BackBufferHeight ? m_pp.BackBufferHeight : 600;
        D3DFORMAT colorFmt = (m_pp.BackBufferFormat != D3DFMT_UNKNOWN) ? m_pp.BackBufferFormat : D3DFMT_X8R8G8B8;
        D3DFORMAT depthFmt = (m_pp.AutoDepthStencilFormat != D3DFMT_UNKNOWN) ? m_pp.AutoDepthStencilFormat : D3DFMT_D24S8;

        if (m_currentRT) m_currentRT->Release();
        if (m_currentDS) m_currentDS->Release();
        if (m_defaultRT) m_defaultRT->Release();
        if (m_defaultDS) m_defaultDS->Release();

        m_defaultRT = new GL3Surface(this, w, h, colorFmt, D3DUSAGE_RENDERTARGET, D3DPOOL_DEFAULT, m_pp.MultiSampleType);
        m_defaultDS = new GL3Surface(this, w, h, depthFmt, D3DUSAGE_DEPTHSTENCIL, D3DPOOL_DEFAULT, m_pp.MultiSampleType);
        m_currentRT = m_defaultRT;
        m_currentRT->AddRef();
        m_currentDS = m_defaultDS;
        m_currentDS->AddRef();

        m_viewport = {0, 0, w, h, 0.0f, 1.0f};
        InitDefaultStates();
        return D3D_OK;
    }
    HRESULT STDMETHODCALLTYPE Present(CONST RECT*, CONST RECT*, HWND, CONST RGNDATA*) override {
        ++g_statPresents;
        GL3SwapBuffersCallback cb = nullptr;
        void* ud = nullptr;
        {
            std::lock_guard<std::mutex> lock(g_backendMutex);
            cb = g_swapCallback;
            ud = g_swapUserData;
        }
        if (cb) cb(ud);
        return D3D_OK;
    }
    HRESULT STDMETHODCALLTYPE GetBackBuffer(UINT BackBuffer, D3DBACKBUFFER_TYPE, IDirect3DSurface8** ppBackBuffer) override {
        if (!ppBackBuffer || BackBuffer != 0) return D3DERR_INVALIDCALL;
        m_defaultRT->AddRef();
        *ppBackBuffer = m_defaultRT;
        return D3D_OK;
    }
    HRESULT STDMETHODCALLTYPE GetRasterStatus(D3DRASTER_STATUS* pRasterStatus) override {
        if (!pRasterStatus) return D3DERR_INVALIDCALL;
        pRasterStatus->InVBlank = FALSE;
        pRasterStatus->ScanLine = 0;
        return D3D_OK;
    }
    void STDMETHODCALLTYPE SetGammaRamp(DWORD, CONST D3DGAMMARAMP* pRamp) override {
        if (pRamp) m_gammaRamp = *pRamp;
    }
    void STDMETHODCALLTYPE GetGammaRamp(D3DGAMMARAMP* pRamp) override {
        if (pRamp) *pRamp = m_gammaRamp;
    }

    HRESULT STDMETHODCALLTYPE CreateTexture(UINT Width, UINT Height, UINT Levels, DWORD Usage, D3DFORMAT Format, D3DPOOL Pool, IDirect3DTexture8** ppTexture) override {
        if (!ppTexture || Width == 0 || Height == 0) return D3DERR_INVALIDCALL;
        *ppTexture = new GL3Texture(this, Width, Height, Levels, Usage, Format, Pool);
        return D3D_OK;
    }
    HRESULT STDMETHODCALLTYPE CreateVolumeTexture(UINT Width, UINT Height, UINT Depth, UINT Levels, DWORD Usage, D3DFORMAT Format, D3DPOOL Pool, IDirect3DVolumeTexture8** ppVolumeTexture) override {
        if (!ppVolumeTexture || Width == 0 || Height == 0 || Depth == 0) return D3DERR_INVALIDCALL;
        *ppVolumeTexture = new GL3VolumeTexture(this, Width, Height, Depth, Levels, Usage, Format, Pool);
        return D3D_OK;
    }
    HRESULT STDMETHODCALLTYPE CreateCubeTexture(UINT EdgeLength, UINT Levels, DWORD Usage, D3DFORMAT Format, D3DPOOL Pool, IDirect3DCubeTexture8** ppCubeTexture) override {
        if (!ppCubeTexture || EdgeLength == 0) return D3DERR_INVALIDCALL;
        *ppCubeTexture = new GL3CubeTexture(this, EdgeLength, Levels, Usage, Format, Pool);
        return D3D_OK;
    }
    HRESULT STDMETHODCALLTYPE CreateVertexBuffer(UINT Length, DWORD Usage, DWORD FVF, D3DPOOL Pool, IDirect3DVertexBuffer8** ppVertexBuffer) override {
        if (!ppVertexBuffer || Length == 0) return D3DERR_INVALIDCALL;
        *ppVertexBuffer = new GL3VertexBuffer(this, Length, Usage, FVF, Pool);
        return D3D_OK;
    }
    HRESULT STDMETHODCALLTYPE CreateIndexBuffer(UINT Length, DWORD Usage, D3DFORMAT Format, D3DPOOL Pool, IDirect3DIndexBuffer8** ppIndexBuffer) override {
        if (!ppIndexBuffer || Length == 0) return D3DERR_INVALIDCALL;
        *ppIndexBuffer = new GL3IndexBuffer(this, Length, Usage, Format, Pool);
        return D3D_OK;
    }
    HRESULT STDMETHODCALLTYPE CreateRenderTarget(UINT Width, UINT Height, D3DFORMAT Format, D3DMULTISAMPLE_TYPE MultiSample, BOOL, IDirect3DSurface8** ppSurface) override {
        if (!ppSurface || Width == 0 || Height == 0) return D3DERR_INVALIDCALL;
        *ppSurface = new GL3Surface(this, Width, Height, Format, D3DUSAGE_RENDERTARGET, D3DPOOL_DEFAULT, MultiSample);
        return D3D_OK;
    }
    HRESULT STDMETHODCALLTYPE CreateDepthStencilSurface(UINT Width, UINT Height, D3DFORMAT Format, D3DMULTISAMPLE_TYPE MultiSample, IDirect3DSurface8** ppSurface) override {
        if (!ppSurface || Width == 0 || Height == 0) return D3DERR_INVALIDCALL;
        *ppSurface = new GL3Surface(this, Width, Height, Format, D3DUSAGE_DEPTHSTENCIL, D3DPOOL_DEFAULT, MultiSample);
        return D3D_OK;
    }
    HRESULT STDMETHODCALLTYPE CreateImageSurface(UINT Width, UINT Height, D3DFORMAT Format, IDirect3DSurface8** ppSurface) override {
        if (!ppSurface || Width == 0 || Height == 0) return D3DERR_INVALIDCALL;
        *ppSurface = new GL3Surface(this, Width, Height, Format, 0, D3DPOOL_SYSTEMMEM);
        return D3D_OK;
    }

    HRESULT STDMETHODCALLTYPE CopyRects(IDirect3DSurface8* pSrc, CONST RECT* pSrcRects, UINT cRects,
                                        IDirect3DSurface8* pDst, CONST POINT* pDstPoints) override {
        if (!pSrc || !pDst) return D3DERR_INVALIDCALL;
        if (cRects == 0 || !pSrcRects) {
            return D3DXLoadSurfaceFromSurface(pDst, nullptr, nullptr, pSrc, nullptr, nullptr, D3DX_FILTER_NONE, 0);
        }
        for (UINT i = 0; i < cRects; ++i) {
            RECT sr = pSrcRects[i];
            LONG w = sr.right - sr.left;
            LONG h = sr.bottom - sr.top;
            LONG dx = pDstPoints ? pDstPoints[i].x : sr.left;
            LONG dy = pDstPoints ? pDstPoints[i].y : sr.top;
            RECT dr = {dx, dy, dx + w, dy + h};
            HRESULT hr = D3DXLoadSurfaceFromSurface(pDst, nullptr, &dr, pSrc, nullptr, &sr, D3DX_FILTER_NONE, 0);
            if (FAILED(hr)) return hr;
        }
        return D3D_OK;
    }

    HRESULT STDMETHODCALLTYPE UpdateTexture(IDirect3DBaseTexture8* pSrcTex, IDirect3DBaseTexture8* pDstTex) override {
        if (!pSrcTex || !pDstTex) return D3DERR_INVALIDCALL;
        if (pSrcTex->GetType() != pDstTex->GetType()) return D3DERR_INVALIDCALL;
        if (pSrcTex->GetType() == D3DRTYPE_TEXTURE) {
            auto* s = static_cast<IDirect3DTexture8*>(pSrcTex);
            auto* d = static_cast<IDirect3DTexture8*>(pDstTex);
            UINT levels = std::min(s->GetLevelCount(), d->GetLevelCount());
            for (UINT i = 0; i < levels; ++i) {
                IDirect3DSurface8* ss = nullptr;
                IDirect3DSurface8* ds = nullptr;
                if (SUCCEEDED(s->GetSurfaceLevel(i, &ss)) && SUCCEEDED(d->GetSurfaceLevel(i, &ds))) {
                    D3DXLoadSurfaceFromSurface(ds, nullptr, nullptr, ss, nullptr, nullptr, D3DX_FILTER_NONE, 0);
                }
                if (ss) ss->Release();
                if (ds) ds->Release();
            }
        }
        return D3D_OK;
    }

    HRESULT STDMETHODCALLTYPE GetFrontBuffer(IDirect3DSurface8* pDestSurface) override {
        if (!pDestSurface) return D3DERR_INVALIDCALL;
        if (IsGLActive() && m_defaultRT) {
            D3DSURFACE_DESC d{};
            pDestSurface->GetDesc(&d);
            D3DLOCKED_RECT lr{};
            if (SUCCEEDED(pDestSurface->LockRect(&lr, nullptr, 0)) && lr.pBits) {
                std::vector<RGBA8> pixels(static_cast<size_t>(d.Width) * d.Height);
                glReadPixels(0, 0, static_cast<GLsizei>(d.Width), static_cast<GLsizei>(d.Height),
                             GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
                UINT bpp = BytesPerPixelFmt(d.Format);
                for (UINT y = 0; y < d.Height; ++y) {
                    UINT srcY = d.Height - 1 - y;
                    uint8_t* dstRow = static_cast<uint8_t*>(lr.pBits) + static_cast<size_t>(y) * static_cast<size_t>(lr.Pitch);
                    for (UINT x = 0; x < d.Width; ++x) {
                        PackPixel(dstRow + static_cast<size_t>(x) * bpp, d.Format, pixels[static_cast<size_t>(srcY) * d.Width + x]);
                    }
                }
                pDestSurface->UnlockRect();
            }
            return D3D_OK;
        }
        return D3DXLoadSurfaceFromSurface(pDestSurface, nullptr, nullptr, m_defaultRT, nullptr, nullptr, D3DX_FILTER_NONE, 0);
    }

    HRESULT STDMETHODCALLTYPE SetRenderTarget(IDirect3DSurface8* pRenderTarget, IDirect3DSurface8* pNewZStencil) override {
        GL3Surface* newRT = pRenderTarget ? static_cast<GL3Surface*>(pRenderTarget) : m_defaultRT;
        if (newRT) newRT->AddRef();
        if (m_currentRT) m_currentRT->Release();
        m_currentRT = newRT;

        if (pNewZStencil) {
            auto* newDS = static_cast<GL3Surface*>(pNewZStencil);
            newDS->AddRef();
            if (m_currentDS) m_currentDS->Release();
            m_currentDS = newDS;
        } else if (m_currentRT == m_defaultRT && m_defaultDS) {
            m_defaultDS->AddRef();
            if (m_currentDS) m_currentDS->Release();
            m_currentDS = m_defaultDS;
        }

        if (m_currentRT) {
            m_viewport.X = 0;
            m_viewport.Y = 0;
            m_viewport.Width = m_currentRT->Desc().Width;
            m_viewport.Height = m_currentRT->Desc().Height;
            m_viewport.MinZ = 0.0f;
            m_viewport.MaxZ = 1.0f;
        }

        ++g_statRTSwitches;
        BindCurrentRenderTargetGL();
        return D3D_OK;
    }

    HRESULT STDMETHODCALLTYPE GetRenderTarget(IDirect3DSurface8** ppRenderTarget) override {
        if (!ppRenderTarget) return D3DERR_INVALIDCALL;
        if (m_currentRT) m_currentRT->AddRef();
        *ppRenderTarget = m_currentRT;
        return D3D_OK;
    }

    HRESULT STDMETHODCALLTYPE GetDepthStencilSurface(IDirect3DSurface8** ppZStencilSurface) override {
        if (!ppZStencilSurface) return D3DERR_INVALIDCALL;
        if (!m_currentDS) {
            *ppZStencilSurface = nullptr;
            return D3DERR_NOTFOUND;
        }
        m_currentDS->AddRef();
        *ppZStencilSurface = m_currentDS;
        return D3D_OK;
    }

    HRESULT STDMETHODCALLTYPE BeginScene() override {
        m_inScene = true;
        return D3D_OK;
    }
    HRESULT STDMETHODCALLTYPE EndScene() override {
        m_inScene = false;
        return D3D_OK;
    }

    HRESULT STDMETHODCALLTYPE Clear(DWORD Count, CONST D3DRECT* pRects, DWORD Flags, D3DCOLOR Color, float Z, DWORD Stencil) override {
        if (!IsGLActive()) return D3D_OK;
        BindCurrentRenderTargetGL();

        GLbitfield mask = 0;
        if (Flags & D3DCLEAR_TARGET) {
            float rgba[4];
            ColorToFloat4(Color, rgba);
            glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
            glClearColor(rgba[0], rgba[1], rgba[2], rgba[3]);
            mask |= GL_COLOR_BUFFER_BIT;
        }
        if (Flags & D3DCLEAR_ZBUFFER) {
            glDepthMask(GL_TRUE);
            glClearDepth(static_cast<GLdouble>(Z));
            mask |= GL_DEPTH_BUFFER_BIT;
        }
        if (Flags & D3DCLEAR_STENCIL) {
            glStencilMask(0xFFu);
            glClearStencil(static_cast<GLint>(Stencil));
            mask |= GL_STENCIL_BUFFER_BIT;
        }
        if (mask == 0) return D3D_OK;

        UINT rtH = m_currentRT ? m_currentRT->Desc().Height : m_viewport.Height;
        if (Count > 0 && pRects) {
            glEnable(GL_SCISSOR_TEST);
            for (DWORD i = 0; i < Count; ++i) {
                GLint x = static_cast<GLint>(pRects[i].x1);
                GLint w = static_cast<GLint>(pRects[i].x2 - pRects[i].x1);
                GLint h = static_cast<GLint>(pRects[i].y2 - pRects[i].y1);
                GLint y = static_cast<GLint>(rtH) - static_cast<GLint>(pRects[i].y2);
                if (w > 0 && h > 0) {
                    glScissor(x, y, w, h);
                    glClear(mask);
                }
            }
            glDisable(GL_SCISSOR_TEST);
        } else {
            glEnable(GL_SCISSOR_TEST);
            GLint y = static_cast<GLint>(rtH) - static_cast<GLint>(m_viewport.Y + m_viewport.Height);
            glScissor(static_cast<GLint>(m_viewport.X), y,
                      static_cast<GLsizei>(m_viewport.Width), static_cast<GLsizei>(m_viewport.Height));
            glClear(mask);
            glDisable(GL_SCISSOR_TEST);
        }
        return D3D_OK;
    }

    HRESULT STDMETHODCALLTYPE SetTransform(D3DTRANSFORMSTATETYPE State, CONST D3DMATRIX* pMatrix) override {
        if (!pMatrix) return D3DERR_INVALIDCALL;
        m_transforms[static_cast<UINT>(State)] = *pMatrix;
        return D3D_OK;
    }
    HRESULT STDMETHODCALLTYPE GetTransform(D3DTRANSFORMSTATETYPE State, D3DMATRIX* pMatrix) override {
        if (!pMatrix) return D3DERR_INVALIDCALL;
        auto it = m_transforms.find(static_cast<UINT>(State));
        if (it != m_transforms.end()) {
            *pMatrix = it->second;
        } else {
            D3DXMATRIX id;
            D3DXMatrixIdentity(&id);
            *pMatrix = id;
        }
        return D3D_OK;
    }
    HRESULT STDMETHODCALLTYPE MultiplyTransform(D3DTRANSFORMSTATETYPE State, CONST D3DMATRIX* pMatrix) override {
        if (!pMatrix) return D3DERR_INVALIDCALL;
        D3DMATRIX cur{};
        GetTransform(State, &cur);
        D3DXMATRIX a(cur), b(*pMatrix), out;
        D3DXMatrixMultiply(&out, &b, &a);
        m_transforms[static_cast<UINT>(State)] = out;
        return D3D_OK;
    }

    HRESULT STDMETHODCALLTYPE SetViewport(CONST D3DVIEWPORT8* pViewport) override {
        if (!pViewport) return D3DERR_INVALIDCALL;
        m_viewport = *pViewport;
        ApplyViewportGL();
        return D3D_OK;
    }
    HRESULT STDMETHODCALLTYPE GetViewport(D3DVIEWPORT8* pViewport) override {
        if (!pViewport) return D3DERR_INVALIDCALL;
        *pViewport = m_viewport;
        return D3D_OK;
    }

    HRESULT STDMETHODCALLTYPE SetMaterial(CONST D3DMATERIAL8* pMaterial) override {
        if (!pMaterial) return D3DERR_INVALIDCALL;
        m_material = *pMaterial;
        return D3D_OK;
    }
    HRESULT STDMETHODCALLTYPE GetMaterial(D3DMATERIAL8* pMaterial) override {
        if (!pMaterial) return D3DERR_INVALIDCALL;
        *pMaterial = m_material;
        return D3D_OK;
    }

    HRESULT STDMETHODCALLTYPE SetLight(DWORD Index, CONST D3DLIGHT8* pLight) override {
        if (!pLight) return D3DERR_INVALIDCALL;
        m_lights[Index] = *pLight;
        return D3D_OK;
    }
    HRESULT STDMETHODCALLTYPE GetLight(DWORD Index, D3DLIGHT8* pLight) override {
        if (!pLight) return D3DERR_INVALIDCALL;
        auto it = m_lights.find(Index);
        if (it == m_lights.end()) return D3DERR_INVALIDCALL;
        *pLight = it->second;
        return D3D_OK;
    }
    HRESULT STDMETHODCALLTYPE LightEnable(DWORD Index, BOOL Enable) override {
        m_lightEnabled[Index] = (Enable != FALSE);
        return D3D_OK;
    }
    HRESULT STDMETHODCALLTYPE GetLightEnable(DWORD Index, BOOL* pEnable) override {
        if (!pEnable) return D3DERR_INVALIDCALL;
        auto it = m_lightEnabled.find(Index);
        *pEnable = (it != m_lightEnabled.end() && it->second) ? TRUE : FALSE;
        return D3D_OK;
    }

    HRESULT STDMETHODCALLTYPE SetClipPlane(DWORD Index, CONST float* pPlane) override {
        if (!pPlane || Index >= 6) return D3DERR_INVALIDCALL;
        std::memcpy(m_clipPlanes[Index].data(), pPlane, 4 * sizeof(float));
        return D3D_OK;
    }
    HRESULT STDMETHODCALLTYPE GetClipPlane(DWORD Index, float* pPlane) override {
        if (!pPlane || Index >= 6) return D3DERR_INVALIDCALL;
        std::memcpy(pPlane, m_clipPlanes[Index].data(), 4 * sizeof(float));
        return D3D_OK;
    }

    HRESULT STDMETHODCALLTYPE SetRenderState(D3DRENDERSTATETYPE State, DWORD Value) override {
        UINT idx = static_cast<UINT>(State);
        if (idx < m_renderStates.size()) {
            m_renderStates[idx] = Value;
        }
        return D3D_OK;
    }
    HRESULT STDMETHODCALLTYPE GetRenderState(D3DRENDERSTATETYPE State, DWORD* pValue) override {
        if (!pValue) return D3DERR_INVALIDCALL;
        UINT idx = static_cast<UINT>(State);
        *pValue = (idx < m_renderStates.size()) ? m_renderStates[idx] : 0;
        return D3D_OK;
    }

    HRESULT STDMETHODCALLTYPE BeginStateBlock() override { return D3D_OK; }
    HRESULT STDMETHODCALLTYPE EndStateBlock(DWORD* pToken) override {
        if (!pToken) return D3DERR_INVALIDCALL;
        *pToken = ++m_nextStateBlock;
        return D3D_OK;
    }
    HRESULT STDMETHODCALLTYPE ApplyStateBlock(DWORD) override { return D3D_OK; }
    HRESULT STDMETHODCALLTYPE CaptureStateBlock(DWORD) override { return D3D_OK; }
    HRESULT STDMETHODCALLTYPE DeleteStateBlock(DWORD) override { return D3D_OK; }
    HRESULT STDMETHODCALLTYPE CreateStateBlock(D3DSTATEBLOCKTYPE, DWORD* pToken) override {
        if (!pToken) return D3DERR_INVALIDCALL;
        *pToken = ++m_nextStateBlock;
        return D3D_OK;
    }

    HRESULT STDMETHODCALLTYPE SetClipStatus(CONST D3DCLIPSTATUS8* pClipStatus) override {
        if (!pClipStatus) return D3DERR_INVALIDCALL;
        m_clipStatus = *pClipStatus;
        return D3D_OK;
    }
    HRESULT STDMETHODCALLTYPE GetClipStatus(D3DCLIPSTATUS8* pClipStatus) override {
        if (!pClipStatus) return D3DERR_INVALIDCALL;
        *pClipStatus = m_clipStatus;
        return D3D_OK;
    }

    HRESULT STDMETHODCALLTYPE GetTexture(DWORD Stage, IDirect3DBaseTexture8** ppTexture) override {
        if (!ppTexture || Stage >= m_textures.size()) return D3DERR_INVALIDCALL;
        if (m_textures[Stage]) m_textures[Stage]->AddRef();
        *ppTexture = m_textures[Stage];
        return D3D_OK;
    }
    HRESULT STDMETHODCALLTYPE SetTexture(DWORD Stage, IDirect3DBaseTexture8* pTexture) override {
        if (Stage >= m_textures.size()) return D3DERR_INVALIDCALL;
        if (pTexture) pTexture->AddRef();
        if (m_textures[Stage]) m_textures[Stage]->Release();
        m_textures[Stage] = pTexture;
        return D3D_OK;
    }
    HRESULT STDMETHODCALLTYPE GetTextureStageState(DWORD Stage, D3DTEXTURESTAGESTATETYPE Type, DWORD* pValue) override {
        UINT t = static_cast<UINT>(Type);
        if (!pValue || Stage >= m_tss.size() || t >= m_tss[0].size()) return D3DERR_INVALIDCALL;
        *pValue = m_tss[Stage][t];
        return D3D_OK;
    }
    HRESULT STDMETHODCALLTYPE SetTextureStageState(DWORD Stage, D3DTEXTURESTAGESTATETYPE Type, DWORD Value) override {
        UINT t = static_cast<UINT>(Type);
        if (Stage >= m_tss.size() || t >= m_tss[0].size()) return D3DERR_INVALIDCALL;
        m_tss[Stage][t] = Value;
        return D3D_OK;
    }

    HRESULT STDMETHODCALLTYPE ValidateDevice(DWORD* pNumPasses) override {
        if (pNumPasses) *pNumPasses = 1;
        return D3D_OK;
    }
    HRESULT STDMETHODCALLTYPE GetInfo(DWORD, void*, DWORD) override { return S_FALSE; }
    HRESULT STDMETHODCALLTYPE SetPaletteEntries(UINT, CONST PALETTEENTRY*) override { return D3D_OK; }
    HRESULT STDMETHODCALLTYPE GetPaletteEntries(UINT, PALETTEENTRY*) override { return D3D_OK; }
    HRESULT STDMETHODCALLTYPE SetCurrentTexturePalette(UINT) override { return D3D_OK; }
    HRESULT STDMETHODCALLTYPE GetCurrentTexturePalette(UINT* p) override { if (p) *p = 0; return D3D_OK; }

    HRESULT STDMETHODCALLTYPE DrawPrimitive(D3DPRIMITIVETYPE PrimitiveType, UINT StartVertex, UINT PrimitiveCount) override {
        if (PrimitiveCount == 0) return D3D_OK;
        RecordDrawStats(PrimitiveType, PrimitiveCount);
        if (!IsGLActive() || !m_streams[0].vb) return D3D_OK;

        if (!PrepareDrawGL(m_streams[0].vb->SyncToGL(), m_streams[0].stride, GetActiveFVF())) {
            return D3D_OK;
        }
        UINT vertCount = PrimCountToVertexCount(PrimitiveType, PrimitiveCount);
        glDrawArrays(ToGLPrimType(PrimitiveType), static_cast<GLint>(StartVertex), static_cast<GLsizei>(vertCount));
        return D3D_OK;
    }

    HRESULT STDMETHODCALLTYPE DrawIndexedPrimitive(D3DPRIMITIVETYPE Type, UINT /*minIndex*/, UINT /*NumVertices*/,
                                                   UINT startIndex, UINT primCount) override {
        if (primCount == 0) return D3D_OK;
        RecordDrawStats(Type, primCount);
        if (!IsGLActive() || !m_streams[0].vb || !m_indexBuffer) return D3D_OK;

        if (!PrepareDrawGL(m_streams[0].vb->SyncToGL(), m_streams[0].stride, GetActiveFVF())) {
            return D3D_OK;
        }
        GLuint ebo = m_indexBuffer->SyncToGL();
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo);
        bool is32 = (m_indexBuffer->Format() == D3DFMT_INDEX32);
        GLenum idxType = is32 ? GL_UNSIGNED_INT : GL_UNSIGNED_SHORT;
        size_t idxStride = is32 ? 4u : 2u;
        UINT idxCount = PrimCountToVertexCount(Type, primCount);
        const void* idxPtr = reinterpret_cast<const void*>(static_cast<uintptr_t>(startIndex) * idxStride);

        if (m_baseVertexIndex != 0) {
            glDrawElementsBaseVertex(ToGLPrimType(Type), static_cast<GLsizei>(idxCount), idxType,
                                     idxPtr, static_cast<GLint>(m_baseVertexIndex));
        } else {
            glDrawElements(ToGLPrimType(Type), static_cast<GLsizei>(idxCount), idxType, idxPtr);
        }
        return D3D_OK;
    }

    HRESULT STDMETHODCALLTYPE DrawPrimitiveUP(D3DPRIMITIVETYPE PrimitiveType, UINT PrimitiveCount,
                                              CONST void* pVertexStreamZeroData, UINT VertexStreamZeroStride) override {
        if (PrimitiveCount == 0 || !pVertexStreamZeroData || VertexStreamZeroStride == 0) return D3DERR_INVALIDCALL;
        RecordDrawStats(PrimitiveType, PrimitiveCount);

        // DX8 spec: DrawPrimitiveUP unbinds stream 0
        if (m_streams[0].vb) {
            m_streams[0].vb->Release();
            m_streams[0].vb = nullptr;
            m_streams[0].stride = 0;
        }
        if (!IsGLActive()) return D3D_OK;

        UINT vertCount = PrimCountToVertexCount(PrimitiveType, PrimitiveCount);
        if (m_upVBO == 0) glGenBuffers(1, &m_upVBO);
        glBindBuffer(GL_ARRAY_BUFFER, m_upVBO);
        glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(static_cast<size_t>(vertCount) * VertexStreamZeroStride),
                     pVertexStreamZeroData, GL_STREAM_DRAW);
        ++g_statBufferUploads;

        if (!PrepareDrawGL(m_upVBO, VertexStreamZeroStride, GetActiveFVF())) {
            return D3D_OK;
        }
        glDrawArrays(ToGLPrimType(PrimitiveType), 0, static_cast<GLsizei>(vertCount));
        return D3D_OK;
    }

    HRESULT STDMETHODCALLTYPE DrawIndexedPrimitiveUP(D3DPRIMITIVETYPE PrimitiveType, UINT MinVertexIndex,
                                                     UINT NumVertexIndices, UINT PrimitiveCount,
                                                     CONST void* pIndexData, D3DFORMAT IndexDataFormat,
                                                     CONST void* pVertexStreamZeroData, UINT VertexStreamZeroStride) override {
        if (PrimitiveCount == 0 || !pIndexData || !pVertexStreamZeroData || VertexStreamZeroStride == 0) {
            return D3DERR_INVALIDCALL;
        }
        RecordDrawStats(PrimitiveType, PrimitiveCount);

        if (m_streams[0].vb) { m_streams[0].vb->Release(); m_streams[0].vb = nullptr; m_streams[0].stride = 0; }
        if (m_indexBuffer) { m_indexBuffer->Release(); m_indexBuffer = nullptr; m_baseVertexIndex = 0; }
        if (!IsGLActive()) return D3D_OK;

        UINT idxCount = PrimCountToVertexCount(PrimitiveType, PrimitiveCount);
        bool is32 = (IndexDataFormat == D3DFMT_INDEX32);
        size_t idxStride = is32 ? 4u : 2u;
        size_t vertBytes = static_cast<size_t>(MinVertexIndex + NumVertexIndices) * VertexStreamZeroStride;

        if (m_upVBO == 0) glGenBuffers(1, &m_upVBO);
        glBindBuffer(GL_ARRAY_BUFFER, m_upVBO);
        glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(vertBytes), pVertexStreamZeroData, GL_STREAM_DRAW);
        if (m_upEBO == 0) glGenBuffers(1, &m_upEBO);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m_upEBO);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, static_cast<GLsizeiptr>(idxCount * idxStride), pIndexData, GL_STREAM_DRAW);
        g_statBufferUploads += 2;

        if (!PrepareDrawGL(m_upVBO, VertexStreamZeroStride, GetActiveFVF())) {
            return D3D_OK;
        }
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m_upEBO);
        glDrawElements(ToGLPrimType(PrimitiveType), static_cast<GLsizei>(idxCount),
                       is32 ? GL_UNSIGNED_INT : GL_UNSIGNED_SHORT, nullptr);
        return D3D_OK;
    }

    HRESULT STDMETHODCALLTYPE ProcessVertices(UINT, UINT, UINT, IDirect3DVertexBuffer8*, DWORD) override { return D3D_OK; }

    HRESULT STDMETHODCALLTYPE CreateVertexShader(CONST DWORD* pDeclaration, CONST DWORD* pFunction, DWORD* pHandle, DWORD Usage) override {
        if (!pDeclaration || !pHandle) return D3DERR_INVALIDCALL;
        ShaderEntry entry;
        entry.usage = Usage;
        for (const DWORD* p = pDeclaration; ; ++p) {
            entry.declaration.push_back(*p);
            if (*p == D3DVSD_END() || entry.declaration.size() > 256) break;
        }
        if (pFunction) {
            if (pFunction[0] == 0x53484438u) { // Assembled by our D3DXAssembleShader
                DWORD byteLen = pFunction[1];
                size_t dwordCount = 2 + (byteLen + 3u) / 4u;
                entry.bytecode.assign(pFunction, pFunction + dwordCount);
            } else {
                entry.bytecode.push_back(pFunction[0]);
            }
        }
        DWORD handle = 0x40000001u | ((++m_nextShaderId) << 1);
        m_vertexShaders[handle] = std::move(entry);
        *pHandle = handle;
        return D3D_OK;
    }
    HRESULT STDMETHODCALLTYPE SetVertexShader(DWORD Handle) override {
        m_currentVertexShader = Handle;
        return D3D_OK;
    }
    HRESULT STDMETHODCALLTYPE GetVertexShader(DWORD* pHandle) override {
        if (!pHandle) return D3DERR_INVALIDCALL;
        *pHandle = m_currentVertexShader;
        return D3D_OK;
    }
    HRESULT STDMETHODCALLTYPE DeleteVertexShader(DWORD Handle) override {
        if (m_currentVertexShader == Handle) m_currentVertexShader = 0;
        m_vertexShaders.erase(Handle);
        return D3D_OK;
    }
    HRESULT STDMETHODCALLTYPE SetVertexShaderConstant(DWORD Register, CONST void* pConstantData, DWORD ConstantCount) override {
        if (!pConstantData || Register + ConstantCount > m_vsConstants.size()) return D3DERR_INVALIDCALL;
        std::memcpy(&m_vsConstants[Register], pConstantData, ConstantCount * sizeof(D3DXVECTOR4));
        return D3D_OK;
    }
    HRESULT STDMETHODCALLTYPE GetVertexShaderConstant(DWORD Register, void* pConstantData, DWORD ConstantCount) override {
        if (!pConstantData || Register + ConstantCount > m_vsConstants.size()) return D3DERR_INVALIDCALL;
        std::memcpy(pConstantData, &m_vsConstants[Register], ConstantCount * sizeof(D3DXVECTOR4));
        return D3D_OK;
    }
    HRESULT STDMETHODCALLTYPE GetVertexShaderDeclaration(DWORD Handle, void* pData, DWORD* pSizeOfData) override {
        auto it = m_vertexShaders.find(Handle);
        if (it == m_vertexShaders.end() || !pSizeOfData) return D3DERR_INVALIDCALL;
        DWORD bytes = static_cast<DWORD>(it->second.declaration.size() * sizeof(DWORD));
        if (!pData) { *pSizeOfData = bytes; return D3D_OK; }
        if (*pSizeOfData < bytes) { *pSizeOfData = bytes; return D3DERR_MOREDATA; }
        std::memcpy(pData, it->second.declaration.data(), bytes);
        *pSizeOfData = bytes;
        return D3D_OK;
    }
    HRESULT STDMETHODCALLTYPE GetVertexShaderFunction(DWORD Handle, void* pData, DWORD* pSizeOfData) override {
        auto it = m_vertexShaders.find(Handle);
        if (it == m_vertexShaders.end() || !pSizeOfData) return D3DERR_INVALIDCALL;
        DWORD bytes = static_cast<DWORD>(it->second.bytecode.size() * sizeof(DWORD));
        if (!pData) { *pSizeOfData = bytes; return D3D_OK; }
        if (*pSizeOfData < bytes) { *pSizeOfData = bytes; return D3DERR_MOREDATA; }
        std::memcpy(pData, it->second.bytecode.data(), bytes);
        *pSizeOfData = bytes;
        return D3D_OK;
    }

    HRESULT STDMETHODCALLTYPE SetStreamSource(UINT StreamNumber, IDirect3DVertexBuffer8* pStreamData, UINT Stride) override {
        if (StreamNumber >= m_streams.size()) return D3DERR_INVALIDCALL;
        auto* vb = static_cast<GL3VertexBuffer*>(pStreamData);
        if (vb) vb->AddRef();
        if (m_streams[StreamNumber].vb) m_streams[StreamNumber].vb->Release();
        m_streams[StreamNumber].vb = vb;
        m_streams[StreamNumber].stride = Stride;
        return D3D_OK;
    }
    HRESULT STDMETHODCALLTYPE GetStreamSource(UINT StreamNumber, IDirect3DVertexBuffer8** ppStreamData, UINT* pStride) override {
        if (!ppStreamData || StreamNumber >= m_streams.size()) return D3DERR_INVALIDCALL;
        if (m_streams[StreamNumber].vb) m_streams[StreamNumber].vb->AddRef();
        *ppStreamData = m_streams[StreamNumber].vb;
        if (pStride) *pStride = m_streams[StreamNumber].stride;
        return D3D_OK;
    }
    HRESULT STDMETHODCALLTYPE SetIndices(IDirect3DIndexBuffer8* pIndexData, UINT BaseVertexIndex) override {
        auto* ib = static_cast<GL3IndexBuffer*>(pIndexData);
        if (ib) ib->AddRef();
        if (m_indexBuffer) m_indexBuffer->Release();
        m_indexBuffer = ib;
        m_baseVertexIndex = BaseVertexIndex;
        return D3D_OK;
    }
    HRESULT STDMETHODCALLTYPE GetIndices(IDirect3DIndexBuffer8** ppIndexData, UINT* pBaseVertexIndex) override {
        if (!ppIndexData) return D3DERR_INVALIDCALL;
        if (m_indexBuffer) m_indexBuffer->AddRef();
        *ppIndexData = m_indexBuffer;
        if (pBaseVertexIndex) *pBaseVertexIndex = m_baseVertexIndex;
        return D3D_OK;
    }

    HRESULT STDMETHODCALLTYPE CreatePixelShader(CONST DWORD* pFunction, DWORD* pHandle) override {
        if (!pFunction || !pHandle) return D3DERR_INVALIDCALL;
        ShaderEntry entry;
        if (pFunction[0] == 0x53484438u) {
            DWORD byteLen = pFunction[1];
            size_t dwordCount = 2 + (byteLen + 3u) / 4u;
            entry.bytecode.assign(pFunction, pFunction + dwordCount);
        } else {
            entry.bytecode.push_back(pFunction[0]);
        }
        DWORD handle = 0x50000001u | ((++m_nextShaderId) << 1);
        m_pixelShaders[handle] = std::move(entry);
        *pHandle = handle;
        return D3D_OK;
    }
    HRESULT STDMETHODCALLTYPE SetPixelShader(DWORD Handle) override {
        m_currentPixelShader = Handle;
        return D3D_OK;
    }
    HRESULT STDMETHODCALLTYPE GetPixelShader(DWORD* pHandle) override {
        if (!pHandle) return D3DERR_INVALIDCALL;
        *pHandle = m_currentPixelShader;
        return D3D_OK;
    }
    HRESULT STDMETHODCALLTYPE DeletePixelShader(DWORD Handle) override {
        if (m_currentPixelShader == Handle) m_currentPixelShader = 0;
        m_pixelShaders.erase(Handle);
        return D3D_OK;
    }
    HRESULT STDMETHODCALLTYPE SetPixelShaderConstant(DWORD Register, CONST void* pConstantData, DWORD ConstantCount) override {
        if (!pConstantData || Register + ConstantCount > m_psConstants.size()) return D3DERR_INVALIDCALL;
        std::memcpy(&m_psConstants[Register], pConstantData, ConstantCount * sizeof(D3DXVECTOR4));
        return D3D_OK;
    }
    HRESULT STDMETHODCALLTYPE GetPixelShaderConstant(DWORD Register, void* pConstantData, DWORD ConstantCount) override {
        if (!pConstantData || Register + ConstantCount > m_psConstants.size()) return D3DERR_INVALIDCALL;
        std::memcpy(pConstantData, &m_psConstants[Register], ConstantCount * sizeof(D3DXVECTOR4));
        return D3D_OK;
    }
    HRESULT STDMETHODCALLTYPE GetPixelShaderFunction(DWORD Handle, void* pData, DWORD* pSizeOfData) override {
        auto it = m_pixelShaders.find(Handle);
        if (it == m_pixelShaders.end() || !pSizeOfData) return D3DERR_INVALIDCALL;
        DWORD bytes = static_cast<DWORD>(it->second.bytecode.size() * sizeof(DWORD));
        if (!pData) { *pSizeOfData = bytes; return D3D_OK; }
        if (*pSizeOfData < bytes) { *pSizeOfData = bytes; return D3DERR_MOREDATA; }
        std::memcpy(pData, it->second.bytecode.data(), bytes);
        *pSizeOfData = bytes;
        return D3D_OK;
    }

    HRESULT STDMETHODCALLTYPE DrawRectPatch(UINT, CONST float*, CONST void*) override { return D3D_OK; }
    HRESULT STDMETHODCALLTYPE DrawTriPatch(UINT, CONST float*, CONST void*) override { return D3D_OK; }
    HRESULT STDMETHODCALLTYPE DeletePatch(UINT) override { return D3D_OK; }

private:
    struct StreamBinding {
        GL3VertexBuffer* vb = nullptr;
        UINT stride = 0;
    };
    struct ShaderEntry {
        DWORD usage = 0;
        std::vector<DWORD> declaration;
        std::vector<DWORD> bytecode;
    };

    void InitDefaultStates() {
        m_renderStates.fill(0);
        m_renderStates[D3DRS_ZENABLE] = m_pp.EnableAutoDepthStencil ? D3DZB_TRUE : D3DZB_FALSE;
        m_renderStates[D3DRS_FILLMODE] = D3DFILL_SOLID;
        m_renderStates[D3DRS_SHADEMODE] = D3DSHADE_GOURAUD;
        m_renderStates[D3DRS_ZWRITEENABLE] = TRUE;
        m_renderStates[D3DRS_ALPHATESTENABLE] = FALSE;
        m_renderStates[D3DRS_SRCBLEND] = D3DBLEND_ONE;
        m_renderStates[D3DRS_DESTBLEND] = D3DBLEND_ZERO;
        m_renderStates[D3DRS_CULLMODE] = D3DCULL_CCW;
        m_renderStates[D3DRS_ZFUNC] = D3DCMP_LESSEQUAL;
        m_renderStates[D3DRS_ALPHAREF] = 0;
        m_renderStates[D3DRS_ALPHAFUNC] = D3DCMP_ALWAYS;
        m_renderStates[D3DRS_ALPHABLENDENABLE] = FALSE;
        m_renderStates[D3DRS_FOGENABLE] = FALSE;
        m_renderStates[D3DRS_FOGCOLOR] = 0;
        m_renderStates[D3DRS_FOGTABLEMODE] = D3DFOG_NONE;
        m_renderStates[D3DRS_FOGSTART] = FloatToDword(0.0f);
        m_renderStates[D3DRS_FOGEND] = FloatToDword(1.0f);
        m_renderStates[D3DRS_FOGDENSITY] = FloatToDword(1.0f);
        m_renderStates[D3DRS_STENCILENABLE] = FALSE;
        m_renderStates[D3DRS_STENCILFAIL] = D3DSTENCILOP_KEEP;
        m_renderStates[D3DRS_STENCILZFAIL] = D3DSTENCILOP_KEEP;
        m_renderStates[D3DRS_STENCILPASS] = D3DSTENCILOP_KEEP;
        m_renderStates[D3DRS_STENCILFUNC] = D3DCMP_ALWAYS;
        m_renderStates[D3DRS_STENCILREF] = 0;
        m_renderStates[D3DRS_STENCILMASK] = 0xFFFFFFFFu;
        m_renderStates[D3DRS_STENCILWRITEMASK] = 0xFFFFFFFFu;
        m_renderStates[D3DRS_TEXTUREFACTOR] = 0xFFFFFFFFu;
        m_renderStates[D3DRS_CLIPPING] = TRUE;
        m_renderStates[D3DRS_LIGHTING] = TRUE;
        m_renderStates[D3DRS_AMBIENT] = 0;
        m_renderStates[D3DRS_FOGVERTEXMODE] = D3DFOG_NONE;
        m_renderStates[D3DRS_COLORVERTEX] = TRUE;
        m_renderStates[D3DRS_DIFFUSEMATERIALSOURCE] = D3DMCS_COLOR1;
        m_renderStates[D3DRS_SPECULARMATERIALSOURCE] = D3DMCS_COLOR2;
        m_renderStates[D3DRS_AMBIENTMATERIALSOURCE] = D3DMCS_MATERIAL;
        m_renderStates[D3DRS_EMISSIVEMATERIALSOURCE] = D3DMCS_MATERIAL;
        m_renderStates[D3DRS_COLORWRITEENABLE] =
            D3DCOLORWRITEENABLE_RED | D3DCOLORWRITEENABLE_GREEN |
            D3DCOLORWRITEENABLE_BLUE | D3DCOLORWRITEENABLE_ALPHA;
        m_renderStates[D3DRS_BLENDOP] = D3DBLENDOP_ADD;

        for (UINT s = 0; s < m_tss.size(); ++s) {
            m_tss[s].fill(0);
            m_tss[s][D3DTSS_COLOROP] = (s == 0) ? D3DTOP_MODULATE : D3DTOP_DISABLE;
            m_tss[s][D3DTSS_COLORARG1] = D3DTA_TEXTURE;
            m_tss[s][D3DTSS_COLORARG2] = D3DTA_CURRENT;
            m_tss[s][D3DTSS_ALPHAOP] = (s == 0) ? D3DTOP_SELECTARG1 : D3DTOP_DISABLE;
            m_tss[s][D3DTSS_ALPHAARG1] = D3DTA_TEXTURE;
            m_tss[s][D3DTSS_ALPHAARG2] = D3DTA_CURRENT;
            m_tss[s][D3DTSS_TEXCOORDINDEX] = s;
            m_tss[s][D3DTSS_ADDRESSU] = D3DTADDRESS_WRAP;
            m_tss[s][D3DTSS_ADDRESSV] = D3DTADDRESS_WRAP;
            m_tss[s][D3DTSS_ADDRESSW] = D3DTADDRESS_WRAP;
            m_tss[s][D3DTSS_MAGFILTER] = D3DTEXF_LINEAR;
            m_tss[s][D3DTSS_MINFILTER] = D3DTEXF_LINEAR;
            m_tss[s][D3DTSS_MIPFILTER] = D3DTEXF_NONE;
            m_tss[s][D3DTSS_MAXANISOTROPY] = 1;
            m_tss[s][D3DTSS_TEXTURETRANSFORMFLAGS] = D3DTTFF_DISABLE;
        }

        D3DXMATRIX id;
        D3DXMatrixIdentity(&id);
        m_transforms.clear();
        m_transforms[D3DTS_WORLD] = id;
        m_transforms[D3DTS_VIEW] = id;
        m_transforms[D3DTS_PROJECTION] = id;
        for (UINT i = 0; i < 8; ++i) {
            m_transforms[D3DTS_TEXTURE0 + i] = id;
        }

        std::memset(&m_material, 0, sizeof(m_material));
        m_material.Diffuse = {1.0f, 1.0f, 1.0f, 1.0f};
        m_material.Ambient = {1.0f, 1.0f, 1.0f, 1.0f};

        for (UINT i = 0; i < 256; ++i) {
            WORD v = static_cast<WORD>(i << 8);
            m_gammaRamp.red[i] = v;
            m_gammaRamp.green[i] = v;
            m_gammaRamp.blue[i] = v;
        }
    }

    void RecordDrawStats(D3DPRIMITIVETYPE pt, UINT primCount) {
        ++g_statDrawCalls;
        if (pt == D3DPT_TRIANGLELIST || pt == D3DPT_TRIANGLESTRIP || pt == D3DPT_TRIANGLEFAN) {
            g_statTriangles += primCount;
        }
    }

    DWORD GetActiveFVF() const {
        if ((m_currentVertexShader & 1u) == 0 && m_currentVertexShader != 0) {
            return m_currentVertexShader;
        }
        if (m_streams[0].vb && m_streams[0].vb->FVF() != 0) {
            return m_streams[0].vb->FVF();
        }
        return D3DFVF_XYZ | D3DFVF_DIFFUSE;
    }

    bool EnsureProgramGL() {
        if (m_program != 0) return true;
        if (!IsGLActive()) return false;

        auto compile = [](GLenum type, const char* src) -> GLuint {
            GLuint s = glCreateShader(type);
            glShaderSource(s, 1, &src, nullptr);
            glCompileShader(s);
            GLint ok = 0;
            glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
            if (!ok) {
                if (g_config.enableDebugLogs) {
                    char log[1024];
                    glGetShaderInfoLog(s, sizeof(log), nullptr, log);
                    std::fprintf(stderr, "[GL3Backend] Shader compile error: %s\n", log);
                }
                glDeleteShader(s);
                return 0;
            }
            return s;
        };

        GLuint vs = compile(GL_VERTEX_SHADER, kFixedFuncVertSrc);
        GLuint fs = compile(GL_FRAGMENT_SHADER, kFixedFuncFragSrc);
        if (!vs || !fs) {
            if (vs) glDeleteShader(vs);
            if (fs) glDeleteShader(fs);
            return false;
        }

        m_program = glCreateProgram();
        glAttachShader(m_program, vs);
        glAttachShader(m_program, fs);
        glLinkProgram(m_program);
        glDeleteShader(vs);
        glDeleteShader(fs);

        GLint linked = 0;
        glGetProgramiv(m_program, GL_LINK_STATUS, &linked);
        if (!linked) {
            if (g_config.enableDebugLogs) {
                char log[1024];
                glGetProgramInfoLog(m_program, sizeof(log), nullptr, log);
                std::fprintf(stderr, "[GL3Backend] Program link error: %s\n", log);
            }
            glDeleteProgram(m_program);
            m_program = 0;
            return false;
        }

        if (m_vao == 0) {
            glGenVertexArrays(1, &m_vao);
        }
        return true;
    }

    void BindCurrentRenderTargetGL() {
        if (!IsGLActive()) return;
        if (!m_currentRT || m_currentRT == m_defaultRT) {
            glBindFramebuffer(GL_FRAMEBUFFER, 0);
            ApplyViewportGL();
            return;
        }
        if (m_fbo == 0) {
            glGenFramebuffers(1, &m_fbo);
        }
        glBindFramebuffer(GL_FRAMEBUFFER, m_fbo);
        if (m_currentRT->OwnerTexture()) {
            GLuint texId = m_currentRT->OwnerTexture()->SyncToGL();
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D,
                                   texId, static_cast<GLint>(m_currentRT->OwnerLevel()));
        } else {
            GLuint rb = m_currentRT->EnsureGLRenderbuffer();
            glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, rb);
        }

        if (m_currentDS) {
            GLuint dsRb = m_currentDS->EnsureGLRenderbuffer();
            glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, dsRb);
        } else {
            glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, 0);
        }
        ApplyViewportGL();
    }

    void ApplyViewportGL() {
        if (!IsGLActive()) return;
        UINT rtH = m_currentRT ? m_currentRT->Desc().Height : m_viewport.Height;
        GLint glY = static_cast<GLint>(rtH) - static_cast<GLint>(m_viewport.Y + m_viewport.Height);
        glViewport(static_cast<GLint>(m_viewport.X), glY,
                   static_cast<GLsizei>(m_viewport.Width), static_cast<GLsizei>(m_viewport.Height));
        glDepthRange(static_cast<GLdouble>(m_viewport.MinZ), static_cast<GLdouble>(m_viewport.MaxZ));
    }

    void ApplyPipelineStatesGL() {
        // Depth
        if (m_renderStates[D3DRS_ZENABLE] != D3DZB_FALSE) {
            glEnable(GL_DEPTH_TEST);
            glDepthFunc(ToGLCompare(m_renderStates[D3DRS_ZFUNC]));
        } else {
            glDisable(GL_DEPTH_TEST);
        }
        glDepthMask(m_renderStates[D3DRS_ZWRITEENABLE] ? GL_TRUE : GL_FALSE);

        // Alpha blending
        if (m_renderStates[D3DRS_ALPHABLENDENABLE]) {
            glEnable(GL_BLEND);
            glBlendEquation(ToGLBlendOp(m_renderStates[D3DRS_BLENDOP]));
            glBlendFunc(ToGLBlend(m_renderStates[D3DRS_SRCBLEND]),
                        ToGLBlend(m_renderStates[D3DRS_DESTBLEND]));
        } else {
            glDisable(GL_BLEND);
        }

        // Culling
        DWORD cull = m_renderStates[D3DRS_CULLMODE];
        if (cull == D3DCULL_NONE) {
            glDisable(GL_CULL_FACE);
        } else {
            glEnable(GL_CULL_FACE);
            glFrontFace(GL_CW); // D3D8 front faces are CW
            glCullFace((cull == D3DCULL_CW) ? GL_FRONT : GL_BACK);
        }

        // Fill mode
        DWORD fill = m_renderStates[D3DRS_FILLMODE];
        GLenum polyMode = (fill == D3DFILL_WIREFRAME) ? GL_LINE : (fill == D3DFILL_POINT ? GL_POINT : GL_FILL);
        glPolygonMode(GL_FRONT_AND_BACK, polyMode);

        // Stencil
        if (m_renderStates[D3DRS_STENCILENABLE]) {
            glEnable(GL_STENCIL_TEST);
            glStencilFunc(ToGLCompare(m_renderStates[D3DRS_STENCILFUNC]),
                          static_cast<GLint>(m_renderStates[D3DRS_STENCILREF]),
                          m_renderStates[D3DRS_STENCILMASK]);
            glStencilOp(ToGLStencilOp(m_renderStates[D3DRS_STENCILFAIL]),
                        ToGLStencilOp(m_renderStates[D3DRS_STENCILZFAIL]),
                        ToGLStencilOp(m_renderStates[D3DRS_STENCILPASS]));
            glStencilMask(m_renderStates[D3DRS_STENCILWRITEMASK]);
        } else {
            glDisable(GL_STENCIL_TEST);
        }

        // Color write mask
        DWORD cw = m_renderStates[D3DRS_COLORWRITEENABLE];
        glColorMask((cw & D3DCOLORWRITEENABLE_RED) ? GL_TRUE : GL_FALSE,
                    (cw & D3DCOLORWRITEENABLE_GREEN) ? GL_TRUE : GL_FALSE,
                    (cw & D3DCOLORWRITEENABLE_BLUE) ? GL_TRUE : GL_FALSE,
                    (cw & D3DCOLORWRITEENABLE_ALPHA) ? GL_TRUE : GL_FALSE);

        // Z-Bias -> polygon offset
        int zbias = static_cast<int>(m_renderStates[D3DRS_ZBIAS]);
        if (zbias != 0) {
            glEnable(GL_POLYGON_OFFSET_FILL);
            glPolygonOffset(0.0f, static_cast<GLfloat>(-zbias));
        } else {
            glDisable(GL_POLYGON_OFFSET_FILL);
        }
    }

    void BindTexturesGL() {
        for (UINT stage = 0; stage < 2; ++stage) {
            glActiveTexture(GL_TEXTURE0 + stage);
            IDirect3DBaseTexture8* base = m_textures[stage];
            GLint hasTex = 0;
            if (base && base->GetType() == D3DRTYPE_TEXTURE) {
                auto* tex = static_cast<GL3Texture*>(base);
                GLuint id = tex->SyncToGL();
                if (id != 0) {
                    glBindTexture(GL_TEXTURE_2D, id);
                    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, static_cast<GLint>(ToGLWrap(m_tss[stage][D3DTSS_ADDRESSU])));
                    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, static_cast<GLint>(ToGLWrap(m_tss[stage][D3DTSS_ADDRESSV])));

                    DWORD minF = m_tss[stage][D3DTSS_MINFILTER];
                    DWORD mipF = m_tss[stage][D3DTSS_MIPFILTER];
                    DWORD magF = m_tss[stage][D3DTSS_MAGFILTER];
                    GLenum glMag = (magF == D3DTEXF_POINT) ? GL_NEAREST : GL_LINEAR;
                    GLenum glMin = GL_LINEAR;
                    if (tex->GetLevelCount() > 1 && mipF != D3DTEXF_NONE) {
                        if (minF == D3DTEXF_POINT) {
                            glMin = (mipF == D3DTEXF_POINT) ? GL_NEAREST_MIPMAP_NEAREST : GL_NEAREST_MIPMAP_LINEAR;
                        } else {
                            glMin = (mipF == D3DTEXF_POINT) ? GL_LINEAR_MIPMAP_NEAREST : GL_LINEAR_MIPMAP_LINEAR;
                        }
                    } else {
                        glMin = (minF == D3DTEXF_POINT) ? GL_NEAREST : GL_LINEAR;
                    }
                    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, static_cast<GLint>(glMin));
                    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, static_cast<GLint>(glMag));

                    if (minF == D3DTEXF_ANISOTROPIC || magF == D3DTEXF_ANISOTROPIC || g_config.maxAnisotropy > 1) {
                        if (epoxy_has_gl_extension("GL_EXT_texture_filter_anisotropic") || epoxy_gl_version() >= 46) {
                            GLfloat maxAniso = 1.0f;
                            glGetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT, &maxAniso);
                            float req = static_cast<float>(std::max<DWORD>(1u, m_tss[stage][D3DTSS_MAXANISOTROPY]));
                            req = std::min(req, static_cast<float>(std::max<UINT>(1u, g_config.maxAnisotropy)));
                            req = std::min(req, maxAniso);
                            glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY_EXT, req);
                        }
                    }
                    hasTex = 1;
                }
            }
            if (!hasTex) {
                glBindTexture(GL_TEXTURE_2D, 0);
            }
            glUniform1i(glGetUniformLocation(m_program, stage == 0 ? "uTex0" : "uTex1"), static_cast<GLint>(stage));
            glUniform1i(glGetUniformLocation(m_program, stage == 0 ? "uHasTex0" : "uHasTex1"), hasTex);
        }
    }

    bool PrepareDrawGL(GLuint vbo, UINT stride, DWORD fvf) {
        if (!EnsureProgramGL()) return false;
        BindCurrentRenderTargetGL();
        ApplyPipelineStatesGL();

        glUseProgram(m_program);
        glBindVertexArray(m_vao);
        glBindBuffer(GL_ARRAY_BUFFER, vbo);

        // Decode FVF attributes
        for (GLuint loc = 0; loc < 6; ++loc) {
            glDisableVertexAttribArray(loc);
        }
        UINT actualStride = stride ? stride : D3DXGetFVFVertexSize(fvf);
        size_t offset = 0;
        bool isRHW = false;
        bool hasNormal = false;
        bool hasDiffuse = false;

        DWORD posMask = fvf & D3DFVF_POSITION_MASK;
        if (posMask == D3DFVF_XYZRHW) {
            isRHW = true;
            glEnableVertexAttribArray(0);
            glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, static_cast<GLsizei>(actualStride),
                                  reinterpret_cast<const void*>(offset));
            offset += 16;
        } else if (posMask != 0) {
            glEnableVertexAttribArray(0);
            glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, static_cast<GLsizei>(actualStride),
                                  reinterpret_cast<const void*>(offset));
            offset += 12;
            if (posMask >= D3DFVF_XYZB1 && posMask <= D3DFVF_XYZB5) {
                UINT betas = ((posMask - D3DFVF_XYZB1) >> 1) + 1;
                offset += betas * 4;
            }
        }
        if (fvf & D3DFVF_NORMAL) {
            hasNormal = true;
            glEnableVertexAttribArray(1);
            glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, static_cast<GLsizei>(actualStride),
                                  reinterpret_cast<const void*>(offset));
            offset += 12;
        }
        if (fvf & D3DFVF_PSIZE) {
            offset += 4;
        }
        if (fvf & D3DFVF_DIFFUSE) {
            hasDiffuse = true;
            glEnableVertexAttribArray(2);
            glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, GL_TRUE, static_cast<GLsizei>(actualStride),
                                  reinterpret_cast<const void*>(offset));
            offset += 4;
        }
        if (fvf & D3DFVF_SPECULAR) {
            glEnableVertexAttribArray(3);
            glVertexAttribPointer(3, 4, GL_UNSIGNED_BYTE, GL_TRUE, static_cast<GLsizei>(actualStride),
                                  reinterpret_cast<const void*>(offset));
            offset += 4;
        }
        UINT texCount = (fvf & D3DFVF_TEXCOUNT_MASK) >> D3DFVF_TEXCOUNT_SHIFT;
        for (UINT t = 0; t < texCount; ++t) {
            DWORD fmtBits = (fvf >> (16 + t * 2)) & 0x3u;
            GLint comps = (fmtBits == D3DFVF_TEXTUREFORMAT1) ? 1 :
                          (fmtBits == D3DFVF_TEXTUREFORMAT3) ? 3 :
                          (fmtBits == D3DFVF_TEXTUREFORMAT4) ? 4 : 2;
            if (t < 2) {
                glEnableVertexAttribArray(4 + t);
                glVertexAttribPointer(4 + t, comps, GL_FLOAT, GL_FALSE, static_cast<GLsizei>(actualStride),
                                      reinterpret_cast<const void*>(offset));
            }
            offset += static_cast<size_t>(comps) * 4u;
        }

        // Upload transforms
        D3DMATRIX mWorld{}, mView{}, mProj{}, mTex0{}, mTex1{};
        GetTransform(D3DTS_WORLD, &mWorld);
        GetTransform(D3DTS_VIEW, &mView);
        GetTransform(D3DTS_PROJECTION, &mProj);
        GetTransform(D3DTS_TEXTURE0, &mTex0);
        GetTransform(D3DTS_TEXTURE1, &mTex1);

        glUniformMatrix4fv(glGetUniformLocation(m_program, "uWorld"), 1, GL_FALSE, &mWorld._11);
        glUniformMatrix4fv(glGetUniformLocation(m_program, "uView"), 1, GL_FALSE, &mView._11);
        glUniformMatrix4fv(glGetUniformLocation(m_program, "uProj"), 1, GL_FALSE, &mProj._11);
        glUniformMatrix4fv(glGetUniformLocation(m_program, "uTexMat0"), 1, GL_FALSE, &mTex0._11);
        glUniformMatrix4fv(glGetUniformLocation(m_program, "uTexMat1"), 1, GL_FALSE, &mTex1._11);

        glUniform1i(glGetUniformLocation(m_program, "uIsRHW"), isRHW ? 1 : 0);
        glUniform4f(glGetUniformLocation(m_program, "uViewport"),
                    static_cast<float>(m_viewport.X), static_cast<float>(m_viewport.Y),
                    static_cast<float>(m_viewport.Width), static_cast<float>(m_viewport.Height));

        glUniform1i(glGetUniformLocation(m_program, "uTexTransformFlags0"), static_cast<GLint>(m_tss[0][D3DTSS_TEXTURETRANSFORMFLAGS]));
        glUniform1i(glGetUniformLocation(m_program, "uTexTransformFlags1"), static_cast<GLint>(m_tss[1][D3DTSS_TEXTURETRANSFORMFLAGS]));
        glUniform1i(glGetUniformLocation(m_program, "uHasDiffuse"), hasDiffuse ? 1 : 0);
        glUniform1i(glGetUniformLocation(m_program, "uHasNormal"), hasNormal ? 1 : 0);
        glUniform1i(glGetUniformLocation(m_program, "uLightingEnabled"), m_renderStates[D3DRS_LIGHTING] ? 1 : 0);
        glUniform1i(glGetUniformLocation(m_program, "uColorVertex"), m_renderStates[D3DRS_COLORVERTEX] ? 1 : 0);
        glUniform1i(glGetUniformLocation(m_program, "uDiffuseSource"), static_cast<GLint>(m_renderStates[D3DRS_DIFFUSEMATERIALSOURCE]));
        glUniform1i(glGetUniformLocation(m_program, "uAmbientSource"), static_cast<GLint>(m_renderStates[D3DRS_AMBIENTMATERIALSOURCE]));
        glUniform1i(glGetUniformLocation(m_program, "uEmissiveSource"), static_cast<GLint>(m_renderStates[D3DRS_EMISSIVEMATERIALSOURCE]));

        float amb[4];
        ColorToFloat4(m_renderStates[D3DRS_AMBIENT], amb);
        glUniform4fv(glGetUniformLocation(m_program, "uAmbientColor"), 1, amb);
        glUniform4f(glGetUniformLocation(m_program, "uMatDiffuse"), m_material.Diffuse.r, m_material.Diffuse.g, m_material.Diffuse.b, m_material.Diffuse.a);
        glUniform4f(glGetUniformLocation(m_program, "uMatAmbient"), m_material.Ambient.r, m_material.Ambient.g, m_material.Ambient.b, m_material.Ambient.a);
        glUniform4f(glGetUniformLocation(m_program, "uMatEmissive"), m_material.Emissive.r, m_material.Emissive.g, m_material.Emissive.b, m_material.Emissive.a);

        // Upload up to 4 lights
        GLint lightEn[4] = {0, 0, 0, 0};
        GLint lightTy[4] = {3, 3, 3, 3};
        float lightPos[12] = {};
        float lightDir[12] = {};
        float lightDiff[16] = {};
        float lightAmb[16] = {};
        float lightAtten[16] = {};
        for (DWORD i = 0; i < 4; ++i) {
            auto enIt = m_lightEnabled.find(i);
            auto lIt = m_lights.find(i);
            if (enIt != m_lightEnabled.end() && enIt->second && lIt != m_lights.end()) {
                lightEn[i] = 1;
                const D3DLIGHT8& l = lIt->second;
                lightTy[i] = static_cast<GLint>(l.Type);
                lightPos[i * 3 + 0] = l.Position.x; lightPos[i * 3 + 1] = l.Position.y; lightPos[i * 3 + 2] = l.Position.z;
                lightDir[i * 3 + 0] = l.Direction.x; lightDir[i * 3 + 1] = l.Direction.y; lightDir[i * 3 + 2] = l.Direction.z;
                lightDiff[i * 4 + 0] = l.Diffuse.r; lightDiff[i * 4 + 1] = l.Diffuse.g; lightDiff[i * 4 + 2] = l.Diffuse.b; lightDiff[i * 4 + 3] = l.Diffuse.a;
                lightAmb[i * 4 + 0] = l.Ambient.r; lightAmb[i * 4 + 1] = l.Ambient.g; lightAmb[i * 4 + 2] = l.Ambient.b; lightAmb[i * 4 + 3] = l.Ambient.a;
                lightAtten[i * 4 + 0] = l.Attenuation0; lightAtten[i * 4 + 1] = l.Attenuation1; lightAtten[i * 4 + 2] = l.Attenuation2; lightAtten[i * 4 + 3] = l.Range;
            }
        }
        glUniform1iv(glGetUniformLocation(m_program, "uLightEnabled"), 4, lightEn);
        glUniform1iv(glGetUniformLocation(m_program, "uLightType"), 4, lightTy);
        glUniform3fv(glGetUniformLocation(m_program, "uLightPos"), 4, lightPos);
        glUniform3fv(glGetUniformLocation(m_program, "uLightDir"), 4, lightDir);
        glUniform4fv(glGetUniformLocation(m_program, "uLightDiffuse"), 4, lightDiff);
        glUniform4fv(glGetUniformLocation(m_program, "uLightAmbient"), 4, lightAmb);
        glUniform4fv(glGetUniformLocation(m_program, "uLightAtten"), 4, lightAtten);

        // Fog
        DWORD fogMode = m_renderStates[D3DRS_FOGTABLEMODE] != D3DFOG_NONE
                            ? m_renderStates[D3DRS_FOGTABLEMODE]
                            : m_renderStates[D3DRS_FOGVERTEXMODE];
        float fogCol[4];
        ColorToFloat4(m_renderStates[D3DRS_FOGCOLOR], fogCol);
        glUniform1i(glGetUniformLocation(m_program, "uFogEnable"), m_renderStates[D3DRS_FOGENABLE] ? 1 : 0);
        glUniform1i(glGetUniformLocation(m_program, "uFogMode"), static_cast<GLint>(fogMode));
        glUniform1f(glGetUniformLocation(m_program, "uFogStart"), DwordToFloat(m_renderStates[D3DRS_FOGSTART]));
        glUniform1f(glGetUniformLocation(m_program, "uFogEnd"), DwordToFloat(m_renderStates[D3DRS_FOGEND]));
        glUniform1f(glGetUniformLocation(m_program, "uFogDensity"), DwordToFloat(m_renderStates[D3DRS_FOGDENSITY]));
        glUniform4fv(glGetUniformLocation(m_program, "uFogColor"), 1, fogCol);

        // Texture stages & alpha test
        GLint cOp[2] = {static_cast<GLint>(m_tss[0][D3DTSS_COLOROP]), static_cast<GLint>(m_tss[1][D3DTSS_COLOROP])};
        GLint cA1[2] = {static_cast<GLint>(m_tss[0][D3DTSS_COLORARG1]), static_cast<GLint>(m_tss[1][D3DTSS_COLORARG1])};
        GLint cA2[2] = {static_cast<GLint>(m_tss[0][D3DTSS_COLORARG2]), static_cast<GLint>(m_tss[1][D3DTSS_COLORARG2])};
        GLint aOp[2] = {static_cast<GLint>(m_tss[0][D3DTSS_ALPHAOP]), static_cast<GLint>(m_tss[1][D3DTSS_ALPHAOP])};
        GLint aA1[2] = {static_cast<GLint>(m_tss[0][D3DTSS_ALPHAARG1]), static_cast<GLint>(m_tss[1][D3DTSS_ALPHAARG1])};
        GLint aA2[2] = {static_cast<GLint>(m_tss[0][D3DTSS_ALPHAARG2]), static_cast<GLint>(m_tss[1][D3DTSS_ALPHAARG2])};
        glUniform1iv(glGetUniformLocation(m_program, "uColorOp"), 2, cOp);
        glUniform1iv(glGetUniformLocation(m_program, "uColorArg1"), 2, cA1);
        glUniform1iv(glGetUniformLocation(m_program, "uColorArg2"), 2, cA2);
        glUniform1iv(glGetUniformLocation(m_program, "uAlphaOp"), 2, aOp);
        glUniform1iv(glGetUniformLocation(m_program, "uAlphaArg1"), 2, aA1);
        glUniform1iv(glGetUniformLocation(m_program, "uAlphaArg2"), 2, aA2);

        float tfactor[4];
        ColorToFloat4(m_renderStates[D3DRS_TEXTUREFACTOR], tfactor);
        glUniform4fv(glGetUniformLocation(m_program, "uTextureFactor"), 1, tfactor);

        glUniform1i(glGetUniformLocation(m_program, "uAlphaTestEnable"), m_renderStates[D3DRS_ALPHATESTENABLE] ? 1 : 0);
        glUniform1i(glGetUniformLocation(m_program, "uAlphaFunc"), static_cast<GLint>(m_renderStates[D3DRS_ALPHAFUNC]));
        glUniform1f(glGetUniformLocation(m_program, "uAlphaRef"), static_cast<float>(m_renderStates[D3DRS_ALPHAREF] & 0xffu) / 255.0f);

        BindTexturesGL();
        return true;
    }

    std::atomic<ULONG> m_refCount{1};
    IDirect3D8* m_d3d = nullptr;
    D3DDEVICE_CREATION_PARAMETERS m_creationParams{};
    D3DPRESENT_PARAMETERS m_pp{};
    D3DVIEWPORT8 m_viewport{};
    D3DMATERIAL8 m_material{};
    D3DGAMMARAMP m_gammaRamp{};
    D3DCLIPSTATUS8 m_clipStatus{};
    BOOL m_cursorVisible = TRUE;
    bool m_inScene = false;

    GL3Surface* m_defaultRT = nullptr;
    GL3Surface* m_defaultDS = nullptr;
    GL3Surface* m_currentRT = nullptr;
    GL3Surface* m_currentDS = nullptr;

    std::array<DWORD, 256> m_renderStates{};
    std::array<std::array<DWORD, 32>, 8> m_tss{};
    std::array<IDirect3DBaseTexture8*, 8> m_textures{};
    std::array<StreamBinding, 16> m_streams{};
    GL3IndexBuffer* m_indexBuffer = nullptr;
    UINT m_baseVertexIndex = 0;

    std::unordered_map<UINT, D3DMATRIX> m_transforms;
    std::unordered_map<DWORD, D3DLIGHT8> m_lights;
    std::unordered_map<DWORD, bool> m_lightEnabled;
    std::array<std::array<float, 4>, 6> m_clipPlanes{};

    DWORD m_currentVertexShader = 0;
    DWORD m_currentPixelShader = 0;
    DWORD m_nextShaderId = 1;
    DWORD m_nextStateBlock = 1;
    std::unordered_map<DWORD, ShaderEntry> m_vertexShaders;
    std::unordered_map<DWORD, ShaderEntry> m_pixelShaders;
    std::array<D3DXVECTOR4, 96> m_vsConstants{};
    std::array<D3DXVECTOR4, 16> m_psConstants{};

    GLuint m_program = 0;
    GLuint m_vao = 0;
    GLuint m_fbo = 0;
    GLuint m_upVBO = 0;
    GLuint m_upEBO = 0;
};

// Deferred GetDevice definitions
HRESULT STDMETHODCALLTYPE GL3Surface::GetDevice(IDirect3DDevice8** ppDevice) {
    if (!ppDevice) return D3DERR_INVALIDCALL;
    if (m_device) m_device->AddRef();
    *ppDevice = m_device;
    return D3D_OK;
}
HRESULT STDMETHODCALLTYPE GL3Volume::GetDevice(IDirect3DDevice8** ppDevice) {
    if (!ppDevice) return D3DERR_INVALIDCALL;
    if (m_device) m_device->AddRef();
    *ppDevice = m_device;
    return D3D_OK;
}
HRESULT STDMETHODCALLTYPE GL3Texture::GetDevice(IDirect3DDevice8** ppDevice) {
    if (!ppDevice) return D3DERR_INVALIDCALL;
    if (m_device) m_device->AddRef();
    *ppDevice = m_device;
    return D3D_OK;
}
HRESULT STDMETHODCALLTYPE GL3CubeTexture::GetDevice(IDirect3DDevice8** ppDevice) {
    if (!ppDevice) return D3DERR_INVALIDCALL;
    if (m_device) m_device->AddRef();
    *ppDevice = m_device;
    return D3D_OK;
}
HRESULT STDMETHODCALLTYPE GL3VolumeTexture::GetDevice(IDirect3DDevice8** ppDevice) {
    if (!ppDevice) return D3DERR_INVALIDCALL;
    if (m_device) m_device->AddRef();
    *ppDevice = m_device;
    return D3D_OK;
}
HRESULT STDMETHODCALLTYPE GL3VertexBuffer::GetDevice(IDirect3DDevice8** ppDevice) {
    if (!ppDevice) return D3DERR_INVALIDCALL;
    if (m_device) m_device->AddRef();
    *ppDevice = m_device;
    return D3D_OK;
}
HRESULT STDMETHODCALLTYPE GL3IndexBuffer::GetDevice(IDirect3DDevice8** ppDevice) {
    if (!ppDevice) return D3DERR_INVALIDCALL;
    if (m_device) m_device->AddRef();
    *ppDevice = m_device;
    return D3D_OK;
}

// =============================================================================
// GL3Direct3D (IDirect3D8 Implementation with 4K / Widescreen Enumeration)
// =============================================================================

class GL3Direct3D final : public IDirect3D8 {
public:
    GL3Direct3D() { RebuildModes(); }

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID, void** ppvObj) override {
        if (!ppvObj) return E_INVALIDARG;
        *ppvObj = this;
        AddRef();
        return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++m_refCount; }
    ULONG STDMETHODCALLTYPE Release() override {
        ULONG r = --m_refCount;
        if (r == 0) delete this;
        return r;
    }

    HRESULT STDMETHODCALLTYPE RegisterSoftwareDevice(void*) override { return D3D_OK; }
    UINT STDMETHODCALLTYPE GetAdapterCount() override { return 1; }

    HRESULT STDMETHODCALLTYPE GetAdapterIdentifier(UINT Adapter, DWORD, D3DADAPTER_IDENTIFIER8* pIdentifier) override {
        if (!pIdentifier || Adapter != 0) return D3DERR_INVALIDCALL;
        std::memset(pIdentifier, 0, sizeof(*pIdentifier));
        std::snprintf(pIdentifier->Driver, sizeof(pIdentifier->Driver), "libGL.so.1");
        if (IsGLActive()) {
            const char* renderer = reinterpret_cast<const char*>(glGetString(GL_RENDERER));
            std::snprintf(pIdentifier->Description, sizeof(pIdentifier->Description),
                          "OpenGL 3.3 Core (%s)", renderer ? renderer : "Hardware");
        } else {
            std::snprintf(pIdentifier->Description, sizeof(pIdentifier->Description),
                          "OpenGL 3.3 Core (Linux Native Backend)");
        }
        pIdentifier->DriverVersion.HighPart = (6 << 16) | 14;
        pIdentifier->DriverVersion.LowPart = (10 << 16) | 5000;
        pIdentifier->VendorId = 0x10DE; // Modern capable adapter identity
        pIdentifier->DeviceId = 0x0250;
        pIdentifier->SubSysId = 0;
        pIdentifier->Revision = 1;
        pIdentifier->DeviceIdentifier = {0x436E4338u, 0x474C, 0x3333, {0x4C, 0x49, 0x4E, 0x55, 0x58, 0x47, 0x4C, 0x33}};
        pIdentifier->WHQLLevel = 0;
        return D3D_OK;
    }

    UINT STDMETHODCALLTYPE GetAdapterModeCount(UINT Adapter) override {
        if (Adapter != 0) return 0;
        RebuildModes();
        return static_cast<UINT>(m_modes.size());
    }

    HRESULT STDMETHODCALLTYPE EnumAdapterModes(UINT Adapter, UINT Mode, D3DDISPLAYMODE* pMode) override {
        if (Adapter != 0 || !pMode) return D3DERR_INVALIDCALL;
        RebuildModes();
        if (Mode >= m_modes.size()) return D3DERR_INVALIDCALL;
        *pMode = m_modes[Mode];
        return D3D_OK;
    }

    HRESULT STDMETHODCALLTYPE GetAdapterDisplayMode(UINT Adapter, D3DDISPLAYMODE* pMode) override {
        if (Adapter != 0 || !pMode) return D3DERR_INVALIDCALL;
        std::lock_guard<std::mutex> lock(g_backendMutex);
        *pMode = g_desktopMode;
        return D3D_OK;
    }

    HRESULT STDMETHODCALLTYPE CheckDeviceType(UINT Adapter, D3DDEVTYPE, D3DFORMAT DisplayFormat,
                                              D3DFORMAT BackBufferFormat, BOOL) override {
        if (Adapter != 0) return D3DERR_INVALIDCALL;
        if (DisplayFormat == D3DFMT_UNKNOWN || BackBufferFormat == D3DFMT_UNKNOWN) return D3DERR_NOTAVAILABLE;
        return D3D_OK;
    }

    HRESULT STDMETHODCALLTYPE CheckDeviceFormat(UINT Adapter, D3DDEVTYPE, D3DFORMAT,
                                                DWORD Usage, D3DRESOURCETYPE, D3DFORMAT CheckFormat) override {
        if (Adapter != 0) return D3DERR_INVALIDCALL;
        if (Usage & D3DUSAGE_DEPTHSTENCIL) {
            switch (CheckFormat) {
                case D3DFMT_D24S8:
                case D3DFMT_D24X8:
                case D3DFMT_D24X4S4:
                case D3DFMT_D32:
                case D3DFMT_D16:
                case D3DFMT_D16_LOCKABLE:
                case D3DFMT_D15S1:
                    return D3D_OK;
                default:
                    return D3DERR_NOTAVAILABLE;
            }
        }
        if (Usage & D3DUSAGE_RENDERTARGET) {
            switch (CheckFormat) {
                case D3DFMT_A8R8G8B8:
                case D3DFMT_X8R8G8B8:
                case D3DFMT_R5G6B5:
                case D3DFMT_A1R5G5B5:
                case D3DFMT_X1R5G5B5:
                case D3DFMT_A4R4G4B4:
                    return D3D_OK;
                default:
                    return D3DERR_NOTAVAILABLE;
            }
        }
        switch (CheckFormat) {
            case D3DFMT_A8R8G8B8:
            case D3DFMT_X8R8G8B8:
            case D3DFMT_R8G8B8:
            case D3DFMT_R5G6B5:
            case D3DFMT_X1R5G5B5:
            case D3DFMT_A1R5G5B5:
            case D3DFMT_A4R4G4B4:
            case D3DFMT_X4R4G4B4:
            case D3DFMT_A8:
            case D3DFMT_L8:
            case D3DFMT_A8L8:
            case D3DFMT_V8U8:
            case D3DFMT_DXT1:
            case D3DFMT_DXT2:
            case D3DFMT_DXT3:
            case D3DFMT_DXT4:
            case D3DFMT_DXT5:
                return D3D_OK;
            default:
                return D3DERR_NOTAVAILABLE;
        }
    }

    HRESULT STDMETHODCALLTYPE CheckDeviceMultiSampleType(UINT Adapter, D3DDEVTYPE, D3DFORMAT, BOOL,
                                                         D3DMULTISAMPLE_TYPE MultiSampleType) override {
        if (Adapter != 0) return D3DERR_INVALIDCALL;
        if (MultiSampleType == D3DMULTISAMPLE_NONE || MultiSampleType == D3DMULTISAMPLE_2_SAMPLES ||
            MultiSampleType == D3DMULTISAMPLE_4_SAMPLES || MultiSampleType == D3DMULTISAMPLE_8_SAMPLES) {
            return D3D_OK;
        }
        return D3DERR_NOTAVAILABLE;
    }

    HRESULT STDMETHODCALLTYPE CheckDepthStencilMatch(UINT Adapter, D3DDEVTYPE, D3DFORMAT,
                                                     D3DFORMAT, D3DFORMAT DepthStencilFormat) override {
        if (Adapter != 0) return D3DERR_INVALIDCALL;
        return CheckDeviceFormat(Adapter, D3DDEVTYPE_HAL, D3DFMT_X8R8G8B8, D3DUSAGE_DEPTHSTENCIL,
                                 D3DRTYPE_SURFACE, DepthStencilFormat);
    }

    HRESULT STDMETHODCALLTYPE GetDeviceCaps(UINT Adapter, D3DDEVTYPE DeviceType, D3DCAPS8* pCaps) override {
        if (Adapter != 0 || !pCaps) return D3DERR_INVALIDCALL;
        FillModernCaps(pCaps, Adapter, DeviceType);
        return D3D_OK;
    }

    HANDLE STDMETHODCALLTYPE GetAdapterMonitor(UINT) override {
        return reinterpret_cast<HANDLE>(static_cast<uintptr_t>(1));
    }

    HRESULT STDMETHODCALLTYPE CreateDevice(UINT Adapter, D3DDEVTYPE DeviceType, HWND hFocusWindow,
                                           DWORD BehaviorFlags, D3DPRESENT_PARAMETERS* pPresentationParameters,
                                           IDirect3DDevice8** ppReturnedDeviceInterface) override {
        if (Adapter != 0 || !pPresentationParameters || !ppReturnedDeviceInterface) {
            return D3DERR_INVALIDCALL;
        }
        *ppReturnedDeviceInterface = new GL3Device(this, Adapter, DeviceType, hFocusWindow,
                                                   BehaviorFlags, *pPresentationParameters);
        return D3D_OK;
    }

private:
    void RebuildModes() {
        m_modes.clear();
        struct Res { UINT w; UINT h; bool is4x3; };
        static const Res kStandard[] = {
            {800, 600, true},
            {1024, 768, true},
            {1280, 720, false},
            {1280, 800, false},
            {1280, 960, true},
            {1280, 1024, false},
            {1440, 900, false},
            {1600, 900, false},
            {1680, 1050, false},
            {1920, 1080, false},
            {1920, 1200, false},
            {2560, 1080, false},
            {2560, 1440, false},
            {3440, 1440, false},
            {3840, 2160, false},
        };
        static const D3DFORMAT kFmts[] = {D3DFMT_X8R8G8B8, D3DFMT_A8R8G8B8};

        bool allowWide = true;
        D3DDISPLAYMODE customDesktop{};
        bool hasCustom = false;
        {
            std::lock_guard<std::mutex> lock(g_backendMutex);
            allowWide = (g_config.allowNon4x3Modes != FALSE);
            customDesktop = g_desktopMode;
            hasCustom = g_hasCustomDesktopMode;
        }

        for (const auto& r : kStandard) {
            if (!allowWide && !r.is4x3) continue;
            for (D3DFORMAT fmt : kFmts) {
                m_modes.push_back({r.w, r.h, 60, fmt});
            }
        }
        if (hasCustom && customDesktop.Width > 0 && customDesktop.Height > 0) {
            for (D3DFORMAT fmt : kFmts) {
                bool exists = false;
                for (const auto& m : m_modes) {
                    if (m.Width == customDesktop.Width && m.Height == customDesktop.Height && m.Format == fmt) {
                        exists = true;
                        break;
                    }
                }
                if (!exists) {
                    m_modes.push_back({customDesktop.Width, customDesktop.Height,
                                       customDesktop.RefreshRate ? customDesktop.RefreshRate : 60u, fmt});
                }
            }
        }
    }

    std::atomic<ULONG> m_refCount{1};
    std::vector<D3DDISPLAYMODE> m_modes;
};

// =============================================================================
// Native Image Loaders (.DDS, .TGA, .BMP)
// =============================================================================

struct DecodedImage {
    UINT width = 0;
    UINT height = 0;
    UINT mipLevels = 1;
    D3DFORMAT format = D3DFMT_A8R8G8B8;
    D3DXIMAGE_FILEFORMAT fileFormat = D3DXIFF_TGA;
    // Per-mip raw byte arrays in `format`
    std::vector<std::vector<uint8_t>> mips;
};

uint32_t ReadLE32(const uint8_t* p) {
    return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) | (static_cast<uint32_t>(p[3]) << 24);
}
uint16_t ReadLE16(const uint8_t* p) {
    return static_cast<uint16_t>(p[0]) | (static_cast<uint16_t>(p[1]) << 8);
}

bool LoadFileBytes(const char* path, std::vector<uint8_t>& out) {
    if (!path || !path[0]) return false;
    FILE* fp = std::fopen(path, "rb");
    if (!fp) return false;
    if (std::fseek(fp, 0, SEEK_END) != 0) { std::fclose(fp); return false; }
    long sz = std::ftell(fp);
    if (sz <= 0) { std::fclose(fp); return false; }
    std::rewind(fp);
    out.resize(static_cast<size_t>(sz));
    size_t readN = std::fread(out.data(), 1, out.size(), fp);
    std::fclose(fp);
    return readN == out.size();
}

bool DecodeDDS(const std::vector<uint8_t>& buf, DecodedImage& img) {
    if (buf.size() < 128) return false;
    if (buf[0] != 'D' || buf[1] != 'D' || buf[2] != 'S' || buf[3] != ' ') return false;
    const uint8_t* hdr = buf.data() + 4;
    if (ReadLE32(hdr + 0) != 124) return false;

    UINT height = ReadLE32(hdr + 8);
    UINT width = ReadLE32(hdr + 12);
    UINT mipCount = ReadLE32(hdr + 24);
    if (width == 0 || height == 0) return false;
    if (mipCount == 0) mipCount = 1;

    const uint8_t* pf = hdr + 72;
    uint32_t pfFlags = ReadLE32(pf + 4);
    uint32_t fourCC = ReadLE32(pf + 8);
    uint32_t rgbBits = ReadLE32(pf + 12);
    uint32_t rMask = ReadLE32(pf + 16);
    uint32_t gMask = ReadLE32(pf + 20);
    uint32_t bMask = ReadLE32(pf + 24);
    uint32_t aMask = ReadLE32(pf + 28);

    D3DFORMAT fmt = D3DFMT_UNKNOWN;
    bool swapRB = false;
    if (pfFlags & 0x4u) { // DDPF_FOURCC
        if (fourCC == D3DFMT_DXT1) fmt = D3DFMT_DXT1;
        else if (fourCC == D3DFMT_DXT2) fmt = D3DFMT_DXT2;
        else if (fourCC == D3DFMT_DXT3) fmt = D3DFMT_DXT3;
        else if (fourCC == D3DFMT_DXT4) fmt = D3DFMT_DXT4;
        else if (fourCC == D3DFMT_DXT5) fmt = D3DFMT_DXT5;
        else return false;
    } else if (rgbBits == 32) {
        if (rMask == 0x00ff0000u && gMask == 0x0000ff00u && bMask == 0x000000ffu) {
            fmt = (aMask != 0) ? D3DFMT_A8R8G8B8 : D3DFMT_X8R8G8B8;
        } else if (rMask == 0x000000ffu && gMask == 0x0000ff00u && bMask == 0x00ff0000u) {
            fmt = (aMask != 0) ? D3DFMT_A8R8G8B8 : D3DFMT_X8R8G8B8;
            swapRB = true;
        } else {
            fmt = D3DFMT_A8R8G8B8;
        }
    } else if (rgbBits == 24) {
        fmt = D3DFMT_R8G8B8;
        swapRB = (rMask == 0x000000ffu);
    } else if (rgbBits == 16) {
        if (rMask == 0xf800u && gMask == 0x07e0u && bMask == 0x001fu) fmt = D3DFMT_R5G6B5;
        else if (rMask == 0x0f00u && aMask == 0xf000u) fmt = D3DFMT_A4R4G4B4;
        else if (rMask == 0x7c00u && aMask == 0x8000u) fmt = D3DFMT_A1R5G5B5;
        else if (rMask == 0x7c00u) fmt = D3DFMT_X1R5G5B5;
        else fmt = D3DFMT_R5G6B5;
    } else if (rgbBits == 8) {
        fmt = (pfFlags & 0x2u) ? D3DFMT_A8 : D3DFMT_L8;
    } else {
        return false;
    }

    img.width = width;
    img.height = height;
    img.format = fmt;
    img.fileFormat = D3DXIFF_DDS;
    img.mips.clear();

    size_t offset = 128;
    for (UINT m = 0; m < mipCount; ++m) {
        UINT mw = MipDim(width, m);
        UINT mh = MipDim(height, m);
        UINT sz = SurfaceSizeFmt(fmt, mw, mh);
        if (offset + sz > buf.size()) break;
        std::vector<uint8_t> level(buf.begin() + static_cast<ptrdiff_t>(offset),
                                   buf.begin() + static_cast<ptrdiff_t>(offset + sz));
        if (swapRB && (fmt == D3DFMT_A8R8G8B8 || fmt == D3DFMT_X8R8G8B8)) {
            for (size_t i = 0; i + 3 < level.size(); i += 4) {
                std::swap(level[i], level[i + 2]);
            }
        } else if (swapRB && fmt == D3DFMT_R8G8B8) {
            for (size_t i = 0; i + 2 < level.size(); i += 3) {
                std::swap(level[i], level[i + 2]);
            }
        }
        img.mips.push_back(std::move(level));
        offset += sz;
    }
    if (img.mips.empty()) return false;
    img.mipLevels = static_cast<UINT>(img.mips.size());
    return true;
}

bool DecodeBMP(const std::vector<uint8_t>& buf, DecodedImage& img) {
    if (buf.size() < 54 || buf[0] != 'B' || buf[1] != 'M') return false;
    uint32_t dataOff = ReadLE32(buf.data() + 10);
    uint32_t dibSize = ReadLE32(buf.data() + 14);
    if (dibSize < 40) return false;
    int32_t w = static_cast<int32_t>(ReadLE32(buf.data() + 18));
    int32_t hSigned = static_cast<int32_t>(ReadLE32(buf.data() + 22));
    uint16_t bpp = ReadLE16(buf.data() + 28);
    uint32_t compression = ReadLE32(buf.data() + 30);
    if (w <= 0 || hSigned == 0 || compression != 0 || (bpp != 24 && bpp != 32)) return false;

    bool topDown = (hSigned < 0);
    UINT width = static_cast<UINT>(w);
    UINT height = static_cast<UINT>(topDown ? -hSigned : hSigned);
    UINT srcBpp = bpp / 8u;
    UINT srcRowStride = ((width * srcBpp) + 3u) & ~3u;
    if (static_cast<size_t>(dataOff) + static_cast<size_t>(srcRowStride) * height > buf.size()) return false;

    img.width = width;
    img.height = height;
    img.mipLevels = 1;
    img.format = D3DFMT_A8R8G8B8;
    img.fileFormat = D3DXIFF_BMP;
    std::vector<uint8_t> pixels(static_cast<size_t>(width) * height * 4u);

    for (UINT y = 0; y < height; ++y) {
        UINT srcY = topDown ? y : (height - 1u - y);
        const uint8_t* srcRow = buf.data() + dataOff + static_cast<size_t>(srcY) * srcRowStride;
        uint8_t* dstRow = pixels.data() + static_cast<size_t>(y) * width * 4u;
        for (UINT x = 0; x < width; ++x) {
            dstRow[x * 4 + 0] = srcRow[x * srcBpp + 0];
            dstRow[x * 4 + 1] = srcRow[x * srcBpp + 1];
            dstRow[x * 4 + 2] = srcRow[x * srcBpp + 2];
            dstRow[x * 4 + 3] = (srcBpp == 4) ? srcRow[x * srcBpp + 3] : 255u;
        }
    }
    img.mips = {std::move(pixels)};
    return true;
}

bool DecodeTGA(const std::vector<uint8_t>& buf, DecodedImage& img) {
    if (buf.size() < 18) return false;
    uint8_t idLen = buf[0];
    uint8_t colorMapType = buf[1];
    uint8_t imageType = buf[2];
    if (colorMapType != 0) return false;
    if (imageType != 2 && imageType != 3 && imageType != 10 && imageType != 11) return false;

    UINT width = ReadLE16(buf.data() + 12);
    UINT height = ReadLE16(buf.data() + 14);
    uint8_t depth = buf[16];
    uint8_t desc = buf[17];
    if (width == 0 || height == 0) return false;
    if (depth != 8 && depth != 16 && depth != 24 && depth != 32) return false;

    size_t pos = 18u + idLen;
    if (pos >= buf.size()) return false;

    UINT srcBpp = depth / 8u;
    size_t pixelCount = static_cast<size_t>(width) * height;
    std::vector<uint8_t> raw(pixelCount * srcBpp);

    if (imageType == 2 || imageType == 3) {
        if (pos + raw.size() > buf.size()) return false;
        std::memcpy(raw.data(), buf.data() + pos, raw.size());
    } else {
        // RLE compressed
        size_t outIdx = 0;
        while (outIdx < pixelCount && pos < buf.size()) {
            uint8_t hdr = buf[pos++];
            size_t runLen = static_cast<size_t>((hdr & 0x7fu) + 1u);
            if (outIdx + runLen > pixelCount) return false;
            if (hdr & 0x80u) {
                if (pos + srcBpp > buf.size()) return false;
                for (size_t i = 0; i < runLen; ++i) {
                    std::memcpy(raw.data() + (outIdx + i) * srcBpp, buf.data() + pos, srcBpp);
                }
                pos += srcBpp;
            } else {
                if (pos + runLen * srcBpp > buf.size()) return false;
                std::memcpy(raw.data() + outIdx * srcBpp, buf.data() + pos, runLen * srcBpp);
                pos += runLen * srcBpp;
            }
            outIdx += runLen;
        }
        if (outIdx != pixelCount) return false;
    }

    bool topLeft = (desc & 0x20u) != 0;
    img.width = width;
    img.height = height;
    img.mipLevels = 1;
    img.format = D3DFMT_A8R8G8B8;
    img.fileFormat = D3DXIFF_TGA;
    std::vector<uint8_t> pixels(pixelCount * 4u);

    for (UINT y = 0; y < height; ++y) {
        UINT srcY = topLeft ? y : (height - 1u - y);
        const uint8_t* srcRow = raw.data() + static_cast<size_t>(srcY) * width * srcBpp;
        uint8_t* dstRow = pixels.data() + static_cast<size_t>(y) * width * 4u;
        for (UINT x = 0; x < width; ++x) {
            const uint8_t* p = srcRow + static_cast<size_t>(x) * srcBpp;
            if (srcBpp == 4) {
                dstRow[x * 4 + 0] = p[0];
                dstRow[x * 4 + 1] = p[1];
                dstRow[x * 4 + 2] = p[2];
                dstRow[x * 4 + 3] = p[3];
            } else if (srcBpp == 3) {
                dstRow[x * 4 + 0] = p[0];
                dstRow[x * 4 + 1] = p[1];
                dstRow[x * 4 + 2] = p[2];
                dstRow[x * 4 + 3] = 255;
            } else if (srcBpp == 2) {
                RGBA8 c = UnpackPixel(p, D3DFMT_A1R5G5B5);
                dstRow[x * 4 + 0] = c.b;
                dstRow[x * 4 + 1] = c.g;
                dstRow[x * 4 + 2] = c.r;
                dstRow[x * 4 + 3] = c.a;
            } else {
                dstRow[x * 4 + 0] = p[0];
                dstRow[x * 4 + 1] = p[0];
                dstRow[x * 4 + 2] = p[0];
                dstRow[x * 4 + 3] = 255;
            }
        }
    }
    img.mips = {std::move(pixels)};
    return true;
}

bool DecodeImageFile(const char* filename, DecodedImage& img) {
    std::vector<uint8_t> buf;
    if (!LoadFileBytes(filename, buf)) return false;
    if (DecodeDDS(buf, img)) return true;
    if (DecodeBMP(buf, img)) return true;
    if (DecodeTGA(buf, img)) return true;
    return false;
}

} // anonymous namespace

// =============================================================================
// Public Backend Control C API (GL3RenderBackend.h)
// =============================================================================

extern "C" {

void GL3BackendSetContextActive(BOOL active) {
    g_contextOverride = active ? 1 : 0;
}

void GL3BackendResetContextAutoDetect(void) {
    g_contextOverride = -1;
}

BOOL GL3BackendIsContextActive(void) {
    return IsGLActive() ? TRUE : FALSE;
}

void GL3BackendSetSwapCallback(GL3SwapBuffersCallback callback, void* userData) {
    std::lock_guard<std::mutex> lock(g_backendMutex);
    g_swapCallback = callback;
    g_swapUserData = userData;
}

void GL3BackendRegisterDesktopMode(UINT width, UINT height, UINT refreshRate) {
    if (width == 0 || height == 0) return;
    std::lock_guard<std::mutex> lock(g_backendMutex);
    g_desktopMode.Width = width;
    g_desktopMode.Height = height;
    g_desktopMode.RefreshRate = refreshRate ? refreshRate : 60u;
    g_desktopMode.Format = D3DFMT_X8R8G8B8;
    g_hasCustomDesktopMode = true;
}

void GL3BackendSetConfig(const GL3BackendConfig* config) {
    if (!config) return;
    std::lock_guard<std::mutex> lock(g_backendMutex);
    g_config = *config;
    g_modernConfig.maxAnisotropy = std::clamp<UINT>(config->maxAnisotropy ? config->maxAnisotropy : 1u, 1u, 16u);
    g_modernConfig.msaaSamples = SanitizeMSAASamples(config->msaaSamples);
    g_modernConfig.vsyncMode = config->vsyncEnabled ? GL3_VSYNC_ON : GL3_VSYNC_OFF;
    g_modernConfig.allowNon4x3Modes = config->allowNon4x3Modes;
}

void GL3BackendGetConfig(GL3BackendConfig* outConfig) {
    if (!outConfig) return;
    std::lock_guard<std::mutex> lock(g_backendMutex);
    *outConfig = g_config;
}

void GL3BackendSetModernConfig(const GL3ModernConfig* config) {
    if (!config) return;
    std::lock_guard<std::mutex> lock(g_backendMutex);
    GL3ModernConfig sanitized = *config;
    sanitized.maxAnisotropy = std::clamp<UINT>(sanitized.maxAnisotropy ? sanitized.maxAnisotropy : 1u, 1u, 16u);
    sanitized.msaaSamples = SanitizeMSAASamples(sanitized.msaaSamples);
    if (sanitized.vsyncMode > GL3_VSYNC_ADAPTIVE) sanitized.vsyncMode = GL3_VSYNC_ON;
    sanitized.shadowTargetScale = std::clamp<UINT>(sanitized.shadowTargetScale ? sanitized.shadowTargetScale : 1u, 1u, 4u);
    if (sanitized.displayMode > GL3_DISPLAY_WINDOWED) sanitized.displayMode = GL3_DISPLAY_BORDERLESS;
    if (sanitized.uiScale < 0.0f) sanitized.uiScale = 0.0f;
    if (sanitized.uiScale > 4.0f) sanitized.uiScale = 4.0f;
    g_modernConfig = sanitized;

    // Keep legacy GL3BackendConfig synchronized.
    g_config.maxAnisotropy = sanitized.maxAnisotropy;
    g_config.msaaSamples = sanitized.msaaSamples;
    g_config.vsyncEnabled = (sanitized.vsyncMode != GL3_VSYNC_OFF) ? TRUE : FALSE;
    g_config.allowNon4x3Modes = sanitized.allowNon4x3Modes;
}

void GL3BackendGetModernConfig(GL3ModernConfig* outConfig) {
    if (!outConfig) return;
    std::lock_guard<std::mutex> lock(g_backendMutex);
    *outConfig = g_modernConfig;
}

void GL3BackendGetStats(GL3BackendStats* outStats) {
    if (!outStats) return;
    outStats->drawCalls = g_statDrawCalls.load();
    outStats->trianglesSubmitted = g_statTriangles.load();
    outStats->textureUploads = g_statTextureUploads.load();
    outStats->bufferUploads = g_statBufferUploads.load();
    outStats->renderTargetSwitches = g_statRTSwitches.load();
    outStats->presentCount = g_statPresents.load();
    outStats->glContextActive = IsGLActive() ? TRUE : FALSE;
}

void GL3BackendResetStats(void) {
    g_statDrawCalls = 0;
    g_statTriangles = 0;
    g_statTextureUploads = 0;
    g_statBufferUploads = 0;
    g_statRTSwitches = 0;
    g_statPresents = 0;
}

UINT GL3FormatBytesPerPixel(D3DFORMAT format) { return BytesPerPixelFmt(format); }
BOOL GL3FormatIsCompressed(D3DFORMAT format) { return IsCompressedFmt(format) ? TRUE : FALSE; }
UINT GL3FormatRowPitch(D3DFORMAT format, UINT width) { return RowPitchFmt(format, width); }
UINT GL3FormatSurfaceSize(D3DFORMAT format, UINT width, UINT height) { return SurfaceSizeFmt(format, width, height); }

IDirect3D8* WINAPI Direct3DCreate8(UINT /*SDKVersion*/) {
    return new GL3Direct3D();
}

} // extern "C"

// =============================================================================
// D3DX8 Math Functions
// =============================================================================

D3DXMATRIX* WINAPI D3DXMatrixIdentity(D3DXMATRIX* pOut) {
    if (!pOut) return nullptr;
    std::memset(pOut, 0, sizeof(D3DXMATRIX));
    pOut->_11 = pOut->_22 = pOut->_33 = pOut->_44 = 1.0f;
    return pOut;
}

D3DXMATRIX* WINAPI D3DXMatrixMultiply(D3DXMATRIX* pOut, CONST D3DXMATRIX* pM1, CONST D3DXMATRIX* pM2) {
    if (!pOut || !pM1 || !pM2) return nullptr;
    D3DXMATRIX tmp;
    for (int r = 0; r < 4; ++r) {
        for (int c = 0; c < 4; ++c) {
            tmp.m[r][c] = pM1->m[r][0] * pM2->m[0][c] +
                          pM1->m[r][1] * pM2->m[1][c] +
                          pM1->m[r][2] * pM2->m[2][c] +
                          pM1->m[r][3] * pM2->m[3][c];
        }
    }
    *pOut = tmp;
    return pOut;
}

D3DXMATRIX* WINAPI D3DXMatrixInverse(D3DXMATRIX* pOut, float* pDeterminant, CONST D3DXMATRIX* pM) {
    if (!pOut || !pM) return nullptr;
    const float* m = &pM->_11;
    float inv[16];

    inv[0] =  m[5]  * m[10] * m[15] - m[5]  * m[11] * m[14] - m[9]  * m[6]  * m[15] +
              m[9]  * m[7]  * m[14] + m[13] * m[6]  * m[11] - m[13] * m[7]  * m[10];
    inv[4] = -m[4]  * m[10] * m[15] + m[4]  * m[11] * m[14] + m[8]  * m[6]  * m[15] -
              m[8]  * m[7]  * m[14] - m[12] * m[6]  * m[11] + m[12] * m[7]  * m[10];
    inv[8] =  m[4]  * m[9]  * m[15] - m[4]  * m[11] * m[13] - m[8]  * m[5]  * m[15] +
              m[8]  * m[7]  * m[13] + m[12] * m[5]  * m[11] - m[12] * m[7]  * m[9];
    inv[12]= -m[4]  * m[9]  * m[14] + m[4]  * m[10] * m[13] + m[8]  * m[5]  * m[14] -
              m[8]  * m[6]  * m[13] - m[12] * m[5]  * m[10] + m[12] * m[6]  * m[9];

    inv[1] = -m[1]  * m[10] * m[15] + m[1]  * m[11] * m[14] + m[9]  * m[2]  * m[15] -
              m[9]  * m[3]  * m[14] - m[13] * m[2]  * m[11] + m[13] * m[3]  * m[10];
    inv[5] =  m[0]  * m[10] * m[15] - m[0]  * m[11] * m[14] - m[8]  * m[2]  * m[15] +
              m[8]  * m[3]  * m[14] + m[12] * m[2]  * m[11] - m[12] * m[3]  * m[10];
    inv[9] = -m[0]  * m[9]  * m[15] + m[0]  * m[11] * m[13] + m[8]  * m[1]  * m[15] -
              m[8]  * m[3]  * m[13] - m[12] * m[1]  * m[11] + m[12] * m[3]  * m[9];
    inv[13]=  m[0]  * m[9]  * m[14] - m[0]  * m[10] * m[13] - m[8]  * m[1]  * m[14] +
              m[8]  * m[2]  * m[13] + m[12] * m[1]  * m[10] - m[12] * m[2]  * m[9];

    inv[2] =  m[1]  * m[6]  * m[15] - m[1]  * m[7]  * m[14] - m[5]  * m[2]  * m[15] +
              m[5]  * m[3]  * m[14] + m[13] * m[2]  * m[7]  - m[13] * m[3]  * m[6];
    inv[6] = -m[0]  * m[6]  * m[15] + m[0]  * m[7]  * m[14] + m[4]  * m[2]  * m[15] -
              m[4]  * m[3]  * m[14] - m[12] * m[2]  * m[7]  + m[12] * m[3]  * m[6];
    inv[10]=  m[0]  * m[5]  * m[15] - m[0]  * m[7]  * m[13] - m[4]  * m[1]  * m[15] +
              m[4]  * m[3]  * m[13] + m[12] * m[1]  * m[7]  - m[12] * m[3]  * m[5];
    inv[14]= -m[0]  * m[5]  * m[14] + m[0]  * m[6]  * m[13] + m[4]  * m[1]  * m[14] -
              m[4]  * m[2]  * m[13] - m[12] * m[1]  * m[6]  + m[12] * m[2]  * m[5];

    inv[3] = -m[1]  * m[6]  * m[11] + m[1]  * m[7]  * m[10] + m[5]  * m[2]  * m[11] -
              m[5]  * m[3]  * m[10] - m[9]  * m[2]  * m[7]  + m[9]  * m[3]  * m[6];
    inv[7] =  m[0]  * m[6]  * m[11] - m[0]  * m[7]  * m[10] - m[4]  * m[2]  * m[11] +
              m[4]  * m[3]  * m[10] + m[8]  * m[2]  * m[7]  - m[8]  * m[3]  * m[6];
    inv[11]= -m[0]  * m[5]  * m[11] + m[0]  * m[7]  * m[9]  + m[4]  * m[1]  * m[11] -
              m[4]  * m[3]  * m[9]  - m[8]  * m[1]  * m[7]  + m[8]  * m[3]  * m[5];
    inv[15]=  m[0]  * m[5]  * m[10] - m[0]  * m[6]  * m[9]  - m[4]  * m[1]  * m[10] +
              m[4]  * m[2]  * m[9]  + m[8]  * m[1]  * m[6]  - m[8]  * m[2]  * m[5];

    float det = m[0] * inv[0] + m[1] * inv[4] + m[2] * inv[8] + m[3] * inv[12];
    if (pDeterminant) *pDeterminant = det;
    if (std::fabs(det) < 1e-12f) return nullptr;

    float invDet = 1.0f / det;
    float* out = &pOut->_11;
    for (int i = 0; i < 16; ++i) {
        out[i] = inv[i] * invDet;
    }
    return pOut;
}

D3DXMATRIX* WINAPI D3DXMatrixTranspose(D3DXMATRIX* pOut, CONST D3DXMATRIX* pM) {
    if (!pOut || !pM) return nullptr;
    D3DXMATRIX tmp;
    for (int r = 0; r < 4; ++r) {
        for (int c = 0; c < 4; ++c) {
            tmp.m[r][c] = pM->m[c][r];
        }
    }
    *pOut = tmp;
    return pOut;
}

D3DXMATRIX* WINAPI D3DXMatrixTranslation(D3DXMATRIX* pOut, float x, float y, float z) {
    if (!D3DXMatrixIdentity(pOut)) return nullptr;
    pOut->_41 = x;
    pOut->_42 = y;
    pOut->_43 = z;
    return pOut;
}

D3DXMATRIX* WINAPI D3DXMatrixScaling(D3DXMATRIX* pOut, float sx, float sy, float sz) {
    if (!D3DXMatrixIdentity(pOut)) return nullptr;
    pOut->_11 = sx;
    pOut->_22 = sy;
    pOut->_33 = sz;
    return pOut;
}

D3DXMATRIX* WINAPI D3DXMatrixRotationX(D3DXMATRIX* pOut, float Angle) {
    if (!D3DXMatrixIdentity(pOut)) return nullptr;
    float c = std::cos(Angle), s = std::sin(Angle);
    pOut->_22 = c;  pOut->_23 = s;
    pOut->_32 = -s; pOut->_33 = c;
    return pOut;
}

D3DXMATRIX* WINAPI D3DXMatrixRotationY(D3DXMATRIX* pOut, float Angle) {
    if (!D3DXMatrixIdentity(pOut)) return nullptr;
    float c = std::cos(Angle), s = std::sin(Angle);
    pOut->_11 = c; pOut->_13 = -s;
    pOut->_31 = s; pOut->_33 = c;
    return pOut;
}

D3DXMATRIX* WINAPI D3DXMatrixRotationZ(D3DXMATRIX* pOut, float Angle) {
    if (!D3DXMatrixIdentity(pOut)) return nullptr;
    float c = std::cos(Angle), s = std::sin(Angle);
    pOut->_11 = c;  pOut->_12 = s;
    pOut->_21 = -s; pOut->_22 = c;
    return pOut;
}

D3DXMATRIX* WINAPI D3DXMatrixLookAtLH(D3DXMATRIX* pOut, CONST D3DXVECTOR3* pEye,
                                      CONST D3DXVECTOR3* pAt, CONST D3DXVECTOR3* pUp) {
    if (!pOut || !pEye || !pAt || !pUp) return nullptr;
    D3DXVECTOR3 zaxis = *pAt - *pEye;
    D3DXVec3Normalize(&zaxis, &zaxis);
    D3DXVECTOR3 xaxis;
    D3DXVec3Cross(&xaxis, pUp, &zaxis);
    D3DXVec3Normalize(&xaxis, &xaxis);
    D3DXVECTOR3 yaxis;
    D3DXVec3Cross(&yaxis, &zaxis, &xaxis);

    pOut->_11 = xaxis.x; pOut->_12 = yaxis.x; pOut->_13 = zaxis.x; pOut->_14 = 0.0f;
    pOut->_21 = xaxis.y; pOut->_22 = yaxis.y; pOut->_23 = zaxis.y; pOut->_24 = 0.0f;
    pOut->_31 = xaxis.z; pOut->_32 = yaxis.z; pOut->_33 = zaxis.z; pOut->_34 = 0.0f;
    pOut->_41 = -D3DXVec3Dot(&xaxis, pEye);
    pOut->_42 = -D3DXVec3Dot(&yaxis, pEye);
    pOut->_43 = -D3DXVec3Dot(&zaxis, pEye);
    pOut->_44 = 1.0f;
    return pOut;
}

D3DXMATRIX* WINAPI D3DXMatrixPerspectiveFovLH(D3DXMATRIX* pOut, float fovy, float Aspect, float zn, float zf) {
    if (!pOut) return nullptr;
    std::memset(pOut, 0, sizeof(D3DXMATRIX));
    float yScale = 1.0f / std::tan(fovy * 0.5f);
    float xScale = yScale / Aspect;
    pOut->_11 = xScale;
    pOut->_22 = yScale;
    pOut->_33 = zf / (zf - zn);
    pOut->_34 = 1.0f;
    pOut->_43 = (-zn * zf) / (zf - zn);
    return pOut;
}

D3DXMATRIX* WINAPI D3DXMatrixOrthoLH(D3DXMATRIX* pOut, float w, float h, float zn, float zf) {
    if (!pOut) return nullptr;
    std::memset(pOut, 0, sizeof(D3DXMATRIX));
    pOut->_11 = 2.0f / w;
    pOut->_22 = 2.0f / h;
    pOut->_33 = 1.0f / (zf - zn);
    pOut->_43 = -zn / (zf - zn);
    pOut->_44 = 1.0f;
    return pOut;
}

D3DXVECTOR4* WINAPI D3DXVec3Transform(D3DXVECTOR4* pOut, CONST D3DXVECTOR3* pV, CONST D3DXMATRIX* pM) {
    if (!pOut || !pV || !pM) return nullptr;
    float x = pV->x, y = pV->y, z = pV->z;
    pOut->x = x * pM->_11 + y * pM->_21 + z * pM->_31 + pM->_41;
    pOut->y = x * pM->_12 + y * pM->_22 + z * pM->_32 + pM->_42;
    pOut->z = x * pM->_13 + y * pM->_23 + z * pM->_33 + pM->_43;
    pOut->w = x * pM->_14 + y * pM->_24 + z * pM->_34 + pM->_44;
    return pOut;
}

D3DXVECTOR3* WINAPI D3DXVec3TransformCoord(D3DXVECTOR3* pOut, CONST D3DXVECTOR3* pV, CONST D3DXMATRIX* pM) {
    if (!pOut || !pV || !pM) return nullptr;
    D3DXVECTOR4 v;
    D3DXVec3Transform(&v, pV, pM);
    float invW = (std::fabs(v.w) > 1e-12f) ? (1.0f / v.w) : 1.0f;
    pOut->x = v.x * invW;
    pOut->y = v.y * invW;
    pOut->z = v.z * invW;
    return pOut;
}

D3DXVECTOR3* WINAPI D3DXVec3TransformNormal(D3DXVECTOR3* pOut, CONST D3DXVECTOR3* pV, CONST D3DXMATRIX* pM) {
    if (!pOut || !pV || !pM) return nullptr;
    float x = pV->x, y = pV->y, z = pV->z;
    pOut->x = x * pM->_11 + y * pM->_21 + z * pM->_31;
    pOut->y = x * pM->_12 + y * pM->_22 + z * pM->_32;
    pOut->z = x * pM->_13 + y * pM->_23 + z * pM->_33;
    return pOut;
}

D3DXVECTOR3* WINAPI D3DXVec3Normalize(D3DXVECTOR3* pOut, CONST D3DXVECTOR3* pV) {
    if (!pOut || !pV) return nullptr;
    float len = D3DXVec3Length(pV);
    if (len > 1e-12f) {
        float inv = 1.0f / len;
        pOut->x = pV->x * inv;
        pOut->y = pV->y * inv;
        pOut->z = pV->z * inv;
    } else {
        pOut->x = pOut->y = pOut->z = 0.0f;
    }
    return pOut;
}

float WINAPI D3DXVec3Dot(CONST D3DXVECTOR3* pV1, CONST D3DXVECTOR3* pV2) {
    if (!pV1 || !pV2) return 0.0f;
    return pV1->x * pV2->x + pV1->y * pV2->y + pV1->z * pV2->z;
}

D3DXVECTOR3* WINAPI D3DXVec3Cross(D3DXVECTOR3* pOut, CONST D3DXVECTOR3* pV1, CONST D3DXVECTOR3* pV2) {
    if (!pOut || !pV1 || !pV2) return nullptr;
    float x = pV1->y * pV2->z - pV1->z * pV2->y;
    float y = pV1->z * pV2->x - pV1->x * pV2->z;
    float z = pV1->x * pV2->y - pV1->y * pV2->x;
    pOut->x = x; pOut->y = y; pOut->z = z;
    return pOut;
}

float WINAPI D3DXVec3Length(CONST D3DXVECTOR3* pV) {
    if (!pV) return 0.0f;
    return std::sqrt(pV->x * pV->x + pV->y * pV->y + pV->z * pV->z);
}

// =============================================================================
// D3DX8 Core / Vertex / Error / Texture / Surface / Shader Functions
// =============================================================================

UINT WINAPI D3DXGetFVFVertexSize(DWORD FVF) {
    UINT size = 0;
    DWORD pos = FVF & D3DFVF_POSITION_MASK;
    switch (pos) {
        case D3DFVF_XYZ:    size += 12; break;
        case D3DFVF_XYZRHW: size += 16; break;
        case D3DFVF_XYZB1:  size += 16; break;
        case D3DFVF_XYZB2:  size += 20; break;
        case D3DFVF_XYZB3:  size += 24; break;
        case D3DFVF_XYZB4:  size += 28; break;
        case D3DFVF_XYZB5:  size += 32; break;
        default: break;
    }
    if (FVF & D3DFVF_NORMAL)   size += 12;
    if (FVF & D3DFVF_PSIZE)    size += 4;
    if (FVF & D3DFVF_DIFFUSE)  size += 4;
    if (FVF & D3DFVF_SPECULAR) size += 4;

    UINT texCount = (FVF & D3DFVF_TEXCOUNT_MASK) >> D3DFVF_TEXCOUNT_SHIFT;
    for (UINT i = 0; i < texCount; ++i) {
        DWORD fmtBits = (FVF >> (16 + i * 2)) & 0x3u;
        switch (fmtBits) {
            case D3DFVF_TEXTUREFORMAT1: size += 4;  break;
            case D3DFVF_TEXTUREFORMAT2: size += 8;  break;
            case D3DFVF_TEXTUREFORMAT3: size += 12; break;
            case D3DFVF_TEXTUREFORMAT4: size += 16; break;
            default: size += 8; break;
        }
    }
    return size;
}

HRESULT WINAPI D3DXGetErrorStringA(HRESULT hr, LPSTR pBuffer, UINT BufferLen) {
    if (!pBuffer || BufferLen == 0) return D3DERR_INVALIDCALL;
    const char* msg = "Unknown D3D8 error";
    switch (hr) {
        case D3D_OK:                          msg = "D3D_OK"; break;
        case D3DERR_INVALIDCALL:              msg = "D3DERR_INVALIDCALL"; break;
        case D3DERR_NOTAVAILABLE:             msg = "D3DERR_NOTAVAILABLE"; break;
        case D3DERR_OUTOFVIDEOMEMORY:         msg = "D3DERR_OUTOFVIDEOMEMORY"; break;
        case D3DERR_DEVICELOST:               msg = "D3DERR_DEVICELOST"; break;
        case D3DERR_DEVICENOTRESET:           msg = "D3DERR_DEVICENOTRESET"; break;
        case D3DERR_WRONGTEXTUREFORMAT:       msg = "D3DERR_WRONGTEXTUREFORMAT"; break;
        case D3DERR_NOTFOUND:                 msg = "D3DERR_NOTFOUND"; break;
        case E_INVALIDARG:                    msg = "E_INVALIDARG"; break;
        case E_OUTOFMEMORY:                   msg = "E_OUTOFMEMORY"; break;
        case E_FAIL:                          msg = "E_FAIL"; break;
        default: break;
    }
    std::snprintf(pBuffer, BufferLen, "%s (0x%08x)", msg, static_cast<unsigned>(hr));
    return D3D_OK;
}

HRESULT WINAPI D3DXCreateTexture(LPDIRECT3DDEVICE8 pDevice, UINT Width, UINT Height, UINT MipLevels,
                                 DWORD Usage, D3DFORMAT Format, D3DPOOL Pool, LPDIRECT3DTEXTURE8* ppTexture) {
    if (!pDevice || !ppTexture) return D3DERR_INVALIDCALL;
    UINT w = (Width == D3DX_DEFAULT || Width == 0) ? 256u : Width;
    UINT h = (Height == D3DX_DEFAULT || Height == 0) ? 256u : Height;
    UINT mips = (MipLevels == D3DX_DEFAULT) ? 0u : MipLevels;
    D3DFORMAT fmt = (Format == D3DFMT_UNKNOWN) ? D3DFMT_A8R8G8B8 : Format;
    return pDevice->CreateTexture(w, h, mips, Usage, fmt, Pool, ppTexture);
}

HRESULT WINAPI D3DXCreateCubeTexture(LPDIRECT3DDEVICE8 pDevice, UINT Size, UINT MipLevels,
                                     DWORD Usage, D3DFORMAT Format, D3DPOOL Pool,
                                     LPDIRECT3DCUBETEXTURE8* ppCubeTexture) {
    if (!pDevice || !ppCubeTexture) return D3DERR_INVALIDCALL;
    UINT s = (Size == D3DX_DEFAULT || Size == 0) ? 256u : Size;
    UINT mips = (MipLevels == D3DX_DEFAULT) ? 0u : MipLevels;
    D3DFORMAT fmt = (Format == D3DFMT_UNKNOWN) ? D3DFMT_A8R8G8B8 : Format;
    return pDevice->CreateCubeTexture(s, mips, Usage, fmt, Pool, ppCubeTexture);
}

HRESULT WINAPI D3DXCreateVolumeTexture(LPDIRECT3DDEVICE8 pDevice, UINT Width, UINT Height, UINT Depth,
                                       UINT MipLevels, DWORD Usage, D3DFORMAT Format, D3DPOOL Pool,
                                       LPDIRECT3DVOLUMETEXTURE8* ppVolumeTexture) {
    if (!pDevice || !ppVolumeTexture) return D3DERR_INVALIDCALL;
    UINT w = (Width == D3DX_DEFAULT || Width == 0) ? 64u : Width;
    UINT h = (Height == D3DX_DEFAULT || Height == 0) ? 64u : Height;
    UINT d = (Depth == D3DX_DEFAULT || Depth == 0) ? 64u : Depth;
    UINT mips = (MipLevels == D3DX_DEFAULT) ? 0u : MipLevels;
    D3DFORMAT fmt = (Format == D3DFMT_UNKNOWN) ? D3DFMT_A8R8G8B8 : Format;
    return pDevice->CreateVolumeTexture(w, h, d, mips, Usage, fmt, Pool, ppVolumeTexture);
}

HRESULT WINAPI D3DXLoadSurfaceFromSurface(LPDIRECT3DSURFACE8 pDestSurface, CONST PALETTEENTRY*,
                                          CONST RECT* pDestRect, LPDIRECT3DSURFACE8 pSrcSurface,
                                          CONST PALETTEENTRY*, CONST RECT* pSrcRect,
                                          DWORD Filter, D3DCOLOR ColorKey) {
    if (!pDestSurface || !pSrcSurface) return D3DERR_INVALIDCALL;
    D3DSURFACE_DESC srcDesc{}, dstDesc{};
    pSrcSurface->GetDesc(&srcDesc);
    pDestSurface->GetDesc(&dstDesc);

    RECT sr = pSrcRect ? *pSrcRect : RECT{0, 0, static_cast<LONG>(srcDesc.Width), static_cast<LONG>(srcDesc.Height)};
    RECT dr = pDestRect ? *pDestRect : RECT{0, 0, static_cast<LONG>(dstDesc.Width), static_cast<LONG>(dstDesc.Height)};

    sr.left = std::clamp<LONG>(sr.left, 0, static_cast<LONG>(srcDesc.Width));
    sr.right = std::clamp<LONG>(sr.right, sr.left, static_cast<LONG>(srcDesc.Width));
    sr.top = std::clamp<LONG>(sr.top, 0, static_cast<LONG>(srcDesc.Height));
    sr.bottom = std::clamp<LONG>(sr.bottom, sr.top, static_cast<LONG>(srcDesc.Height));

    dr.left = std::clamp<LONG>(dr.left, 0, static_cast<LONG>(dstDesc.Width));
    dr.right = std::clamp<LONG>(dr.right, dr.left, static_cast<LONG>(dstDesc.Width));
    dr.top = std::clamp<LONG>(dr.top, 0, static_cast<LONG>(dstDesc.Height));
    dr.bottom = std::clamp<LONG>(dr.bottom, dr.top, static_cast<LONG>(dstDesc.Height));

    UINT srcW = static_cast<UINT>(sr.right - sr.left);
    UINT srcH = static_cast<UINT>(sr.bottom - sr.top);
    UINT dstW = static_cast<UINT>(dr.right - dr.left);
    UINT dstH = static_cast<UINT>(dr.bottom - dr.top);
    if (srcW == 0 || srcH == 0 || dstW == 0 || dstH == 0) return D3D_OK;

    D3DLOCKED_RECT srcLock{}, dstLock{};
    HRESULT hr = pSrcSurface->LockRect(&srcLock, nullptr, D3DLOCK_READONLY);
    if (FAILED(hr)) return hr;
    hr = pDestSurface->LockRect(&dstLock, nullptr, 0);
    if (FAILED(hr)) {
        pSrcSurface->UnlockRect();
        return hr;
    }

    // Fast path: identical compressed format & full-surface copy
    if (IsCompressedFmt(srcDesc.Format) && srcDesc.Format == dstDesc.Format &&
        srcDesc.Width == dstDesc.Width && srcDesc.Height == dstDesc.Height &&
        srcW == srcDesc.Width && srcH == srcDesc.Height && dstW == dstDesc.Width && dstH == dstDesc.Height) {
        size_t sz = SurfaceSizeFmt(srcDesc.Format, srcDesc.Width, srcDesc.Height);
        std::memcpy(dstLock.pBits, srcLock.pBits, sz);
        pDestSurface->UnlockRect();
        pSrcSurface->UnlockRect();
        return D3D_OK;
    }

    if (IsCompressedFmt(dstDesc.Format)) {
        // Software encoding into DXT is not needed for runtime loading (DDS loads directly).
        pDestSurface->UnlockRect();
        pSrcSurface->UnlockRect();
        return D3DERR_INVALIDCALL;
    }

    std::vector<RGBA8> srcRgba;
    DecodeSurfaceToRGBA8(static_cast<const uint8_t*>(srcLock.pBits), srcDesc.Width, srcDesc.Height,
                         static_cast<UINT>(srcLock.Pitch), srcDesc.Format, srcRgba);

    bool usePoint = (Filter == D3DX_FILTER_NONE) || ((Filter & 0xFFFFu) == D3DX_FILTER_POINT);
    UINT dstBpp = BytesPerPixelFmt(dstDesc.Format);
    uint8_t* dstBase = static_cast<uint8_t*>(dstLock.pBits);

    uint8_t ckR = static_cast<uint8_t>((ColorKey >> 16) & 0xffu);
    uint8_t ckG = static_cast<uint8_t>((ColorKey >> 8) & 0xffu);
    uint8_t ckB = static_cast<uint8_t>(ColorKey & 0xffu);

    for (UINT dy = 0; dy < dstH; ++dy) {
        uint8_t* dstRow = dstBase + static_cast<size_t>(static_cast<UINT>(dr.top) + dy) * static_cast<size_t>(dstLock.Pitch);
        for (UINT dx = 0; dx < dstW; ++dx) {
            RGBA8 out{};
            if (usePoint || (srcW == dstW && srcH == dstH)) {
                UINT sx = static_cast<UINT>(sr.left) + (dx * srcW) / dstW;
                UINT sy = static_cast<UINT>(sr.top) + (dy * srcH) / dstH;
                out = srcRgba[static_cast<size_t>(sy) * srcDesc.Width + sx];
            } else {
                // Box filter over mapped source footprint (handles both downscaling and upscaling cleanly)
                float x0 = static_cast<float>(sr.left) + (static_cast<float>(dx) * srcW) / dstW;
                float x1 = static_cast<float>(sr.left) + (static_cast<float>(dx + 1) * srcW) / dstW;
                float y0 = static_cast<float>(sr.top) + (static_cast<float>(dy) * srcH) / dstH;
                float y1 = static_cast<float>(sr.top) + (static_cast<float>(dy + 1) * srcH) / dstH;

                UINT ix0 = static_cast<UINT>(std::floor(x0));
                UINT ix1 = std::max(ix0 + 1u, static_cast<UINT>(std::ceil(x1)));
                UINT iy0 = static_cast<UINT>(std::floor(y0));
                UINT iy1 = std::max(iy0 + 1u, static_cast<UINT>(std::ceil(y1)));
                ix1 = std::min(ix1, static_cast<UINT>(sr.right));
                iy1 = std::min(iy1, static_cast<UINT>(sr.bottom));

                uint32_t sumR = 0, sumG = 0, sumB = 0, sumA = 0, count = 0;
                for (UINT sy = iy0; sy < iy1; ++sy) {
                    for (UINT sx = ix0; sx < ix1; ++sx) {
                        const RGBA8& p = srcRgba[static_cast<size_t>(sy) * srcDesc.Width + sx];
                        sumR += p.r; sumG += p.g; sumB += p.b; sumA += p.a;
                        ++count;
                    }
                }
                if (count > 0) {
                    out.r = static_cast<uint8_t>((sumR + count / 2u) / count);
                    out.g = static_cast<uint8_t>((sumG + count / 2u) / count);
                    out.b = static_cast<uint8_t>((sumB + count / 2u) / count);
                    out.a = static_cast<uint8_t>((sumA + count / 2u) / count);
                }
            }

            if (ColorKey != 0 && out.r == ckR && out.g == ckG && out.b == ckB) {
                out = {0, 0, 0, 0};
            }
            PackPixel(dstRow + static_cast<size_t>(static_cast<UINT>(dr.left) + dx) * dstBpp, dstDesc.Format, out);
        }
    }

    pDestSurface->UnlockRect();
    pSrcSurface->UnlockRect();
    return D3D_OK;
}

HRESULT WINAPI D3DXFilterTexture(LPDIRECT3DBASETEXTURE8 pBaseTexture, CONST PALETTEENTRY* pPalette,
                                 UINT SrcLevel, DWORD Filter) {
    if (!pBaseTexture) return D3DERR_INVALIDCALL;
    if (SrcLevel == D3DX_DEFAULT) SrcLevel = 0;
    DWORD actualFilter = (Filter == D3DX_DEFAULT) ? D3DX_FILTER_BOX : Filter;

    if (pBaseTexture->GetType() == D3DRTYPE_TEXTURE) {
        auto* tex = static_cast<IDirect3DTexture8*>(pBaseTexture);
        UINT levels = tex->GetLevelCount();
        if (SrcLevel >= levels) return D3DERR_INVALIDCALL;
        for (UINT lvl = SrcLevel + 1; lvl < levels; ++lvl) {
            IDirect3DSurface8* src = nullptr;
            IDirect3DSurface8* dst = nullptr;
            if (SUCCEEDED(tex->GetSurfaceLevel(lvl - 1, &src)) &&
                SUCCEEDED(tex->GetSurfaceLevel(lvl, &dst))) {
                D3DSURFACE_DESC d{};
                dst->GetDesc(&d);
                if (!IsCompressedFmt(d.Format)) {
                    D3DXLoadSurfaceFromSurface(dst, pPalette, nullptr, src, pPalette, nullptr, actualFilter, 0);
                }
            }
            if (src) src->Release();
            if (dst) dst->Release();
        }
        return D3D_OK;
    }

    if (pBaseTexture->GetType() == D3DRTYPE_CUBETEXTURE) {
        auto* cube = static_cast<IDirect3DCubeTexture8*>(pBaseTexture);
        UINT levels = cube->GetLevelCount();
        for (UINT f = 0; f < 6; ++f) {
            auto face = static_cast<D3DCUBEMAP_FACES>(f);
            for (UINT lvl = SrcLevel + 1; lvl < levels; ++lvl) {
                IDirect3DSurface8* src = nullptr;
                IDirect3DSurface8* dst = nullptr;
                if (SUCCEEDED(cube->GetCubeMapSurface(face, lvl - 1, &src)) &&
                    SUCCEEDED(cube->GetCubeMapSurface(face, lvl, &dst))) {
                    D3DSURFACE_DESC d{};
                    dst->GetDesc(&d);
                    if (!IsCompressedFmt(d.Format)) {
                        D3DXLoadSurfaceFromSurface(dst, pPalette, nullptr, src, pPalette, nullptr, actualFilter, 0);
                    }
                }
                if (src) src->Release();
                if (dst) dst->Release();
            }
        }
        return D3D_OK;
    }
    return D3D_OK;
}

HRESULT WINAPI D3DXCreateTextureFromFileExA(LPDIRECT3DDEVICE8 pDevice, LPCSTR pSrcFile,
                                            UINT Width, UINT Height, UINT MipLevels, DWORD Usage,
                                            D3DFORMAT Format, D3DPOOL Pool, DWORD Filter, DWORD MipFilter,
                                            D3DCOLOR ColorKey, D3DXIMAGE_INFO* pSrcInfo,
                                            PALETTEENTRY* pPalette, LPDIRECT3DTEXTURE8* ppTexture) {
    if (!pDevice || !pSrcFile || !ppTexture) return D3DERR_INVALIDCALL;
    *ppTexture = nullptr;

    DecodedImage img;
    if (!DecodeImageFile(pSrcFile, img)) return D3DXERR_INVALIDDATA;

    if (pSrcInfo) {
        pSrcInfo->Width = img.width;
        pSrcInfo->Height = img.height;
        pSrcInfo->Depth = 1;
        pSrcInfo->MipLevels = img.mipLevels;
        pSrcInfo->Format = img.format;
        pSrcInfo->ResourceType = D3DRTYPE_TEXTURE;
        pSrcInfo->ImageFileFormat = img.fileFormat;
    }

    UINT dstW = (Width == D3DX_DEFAULT || Width == 0) ? img.width : Width;
    UINT dstH = (Height == D3DX_DEFAULT || Height == 0) ? img.height : Height;
    D3DFORMAT dstFmt = (Format == D3DFMT_UNKNOWN) ? img.format : Format;
    UINT dstMips = (MipLevels == D3DX_DEFAULT) ? 0u : MipLevels;
    if (IsCompressedFmt(dstFmt) && dstMips == 0) {
        dstMips = img.mipLevels;
    }

    IDirect3DTexture8* tex = nullptr;
    HRESULT hr = pDevice->CreateTexture(dstW, dstH, dstMips, Usage, dstFmt, Pool, &tex);
    if (FAILED(hr) || !tex) return hr;

    UINT texLevels = tex->GetLevelCount();
    UINT directCopyLevels = 0;

    if (dstW == img.width && dstH == img.height && dstFmt == img.format && ColorKey == 0) {
        directCopyLevels = std::min(texLevels, img.mipLevels);
        for (UINT m = 0; m < directCopyLevels; ++m) {
            D3DLOCKED_RECT lr{};
            if (SUCCEEDED(tex->LockRect(m, &lr, nullptr, 0)) && lr.pBits) {
                const auto& srcMip = img.mips[m];
                UINT mw = MipDim(img.width, m);
                UINT mh = MipDim(img.height, m);
                if (IsCompressedFmt(img.format)) {
                    std::memcpy(lr.pBits, srcMip.data(), srcMip.size());
                } else {
                    UINT srcPitch = RowPitchFmt(img.format, mw);
                    for (UINT y = 0; y < mh; ++y) {
                        std::memcpy(static_cast<uint8_t*>(lr.pBits) + static_cast<size_t>(y) * static_cast<size_t>(lr.Pitch),
                                    srcMip.data() + static_cast<size_t>(y) * srcPitch, srcPitch);
                    }
                }
                tex->UnlockRect(m);
            }
        }
    } else {
        // Convert/scale top mip via temporary image surface
        IDirect3DSurface8* tmpSrc = nullptr;
        if (SUCCEEDED(pDevice->CreateImageSurface(img.width, img.height, img.format, &tmpSrc)) && tmpSrc) {
            D3DLOCKED_RECT lr{};
            if (SUCCEEDED(tmpSrc->LockRect(&lr, nullptr, 0)) && lr.pBits) {
                std::memcpy(lr.pBits, img.mips[0].data(), img.mips[0].size());
                tmpSrc->UnlockRect();
            }
            IDirect3DSurface8* dstSurf = nullptr;
            if (SUCCEEDED(tex->GetSurfaceLevel(0, &dstSurf)) && dstSurf) {
                D3DXLoadSurfaceFromSurface(dstSurf, pPalette, nullptr, tmpSrc, nullptr, nullptr,
                                           (Filter == D3DX_DEFAULT) ? D3DX_FILTER_BOX : Filter, ColorKey);
                dstSurf->Release();
            }
            tmpSrc->Release();
            directCopyLevels = 1;
        }
    }

    if (texLevels > directCopyLevels && directCopyLevels > 0 && !IsCompressedFmt(dstFmt)) {
        D3DXFilterTexture(tex, pPalette, directCopyLevels - 1,
                          (MipFilter == D3DX_DEFAULT) ? D3DX_FILTER_BOX : MipFilter);
    }

    *ppTexture = tex;
    return D3D_OK;
}

HRESULT WINAPI D3DXLoadSurfaceFromFileA(LPDIRECT3DSURFACE8 pDestSurface, CONST PALETTEENTRY* pDestPalette,
                                        CONST RECT* pDestRect, LPCSTR pSrcFile, CONST RECT* pSrcRect,
                                        DWORD Filter, D3DCOLOR ColorKey, D3DXIMAGE_INFO* pSrcInfo) {
    if (!pDestSurface || !pSrcFile) return D3DERR_INVALIDCALL;
    DecodedImage img;
    if (!DecodeImageFile(pSrcFile, img)) return D3DXERR_INVALIDDATA;

    if (pSrcInfo) {
        pSrcInfo->Width = img.width;
        pSrcInfo->Height = img.height;
        pSrcInfo->Depth = 1;
        pSrcInfo->MipLevels = img.mipLevels;
        pSrcInfo->Format = img.format;
        pSrcInfo->ResourceType = D3DRTYPE_SURFACE;
        pSrcInfo->ImageFileFormat = img.fileFormat;
    }

    IDirect3DDevice8* dev = nullptr;
    pDestSurface->GetDevice(&dev);
    auto* tmpSrc = new GL3Surface(static_cast<GL3Device*>(dev), img.width, img.height, img.format, 0, D3DPOOL_SYSTEMMEM);
    if (dev) dev->Release();

    std::memcpy(tmpSrc->Data(), img.mips[0].data(), std::min(tmpSrc->DataSize(), img.mips[0].size()));
    HRESULT hr = D3DXLoadSurfaceFromSurface(pDestSurface, pDestPalette, pDestRect, tmpSrc, nullptr, pSrcRect, Filter, ColorKey);
    tmpSrc->Release();
    return hr;
}

HRESULT WINAPI D3DXCreateSurfaceFromFileA(LPDIRECT3DDEVICE8 pDevice, LPCSTR pSrcFile, D3DFORMAT Format,
                                          LPDIRECT3DSURFACE8* ppSurface, D3DXIMAGE_INFO* pSrcInfo) {
    if (!pDevice || !pSrcFile || !ppSurface) return D3DERR_INVALIDCALL;
    *ppSurface = nullptr;
    DecodedImage img;
    if (!DecodeImageFile(pSrcFile, img)) return D3DXERR_INVALIDDATA;

    if (pSrcInfo) {
        pSrcInfo->Width = img.width;
        pSrcInfo->Height = img.height;
        pSrcInfo->Depth = 1;
        pSrcInfo->MipLevels = img.mipLevels;
        pSrcInfo->Format = img.format;
        pSrcInfo->ResourceType = D3DRTYPE_SURFACE;
        pSrcInfo->ImageFileFormat = img.fileFormat;
    }

    D3DFORMAT dstFmt = (Format == D3DFMT_UNKNOWN) ? img.format : Format;
    IDirect3DSurface8* surf = nullptr;
    HRESULT hr = pDevice->CreateImageSurface(img.width, img.height, dstFmt, &surf);
    if (FAILED(hr) || !surf) return hr;

    auto* tmpSrc = new GL3Surface(static_cast<GL3Device*>(pDevice), img.width, img.height, img.format, 0, D3DPOOL_SYSTEMMEM);
    std::memcpy(tmpSrc->Data(), img.mips[0].data(), std::min(tmpSrc->DataSize(), img.mips[0].size()));
    hr = D3DXLoadSurfaceFromSurface(surf, nullptr, nullptr, tmpSrc, nullptr, nullptr, D3DX_FILTER_NONE, 0);
    tmpSrc->Release();
    if (FAILED(hr)) {
        surf->Release();
        return hr;
    }
    *ppSurface = surf;
    return D3D_OK;
}

HRESULT WINAPI D3DXAssembleShader(LPCVOID pSrcData, UINT SrcDataLen, DWORD /*Flags*/,
                                  LPD3DXBUFFER* ppConstants, LPD3DXBUFFER* ppCompiledShader,
                                  LPD3DXBUFFER* ppCompilationErrors) {
    if (ppConstants) *ppConstants = nullptr;
    if (ppCompiledShader) *ppCompiledShader = nullptr;
    if (ppCompilationErrors) *ppCompilationErrors = nullptr;

    if (!pSrcData || SrcDataLen == 0) {
        if (ppCompilationErrors) {
            const char* err = "D3DXAssembleShader: empty shader source\n";
            std::vector<uint8_t> errBuf(err, err + std::strlen(err) + 1);
            *ppCompilationErrors = new GL3ShaderBuffer(std::move(errBuf));
        }
        return D3DERR_INVALIDCALL;
    }

    // Encode header [magic=0x53484438 ("8DHS"), byteLength] + padded source text
    UINT paddedLen = (SrcDataLen + 1u + 3u) & ~3u;
    std::vector<uint8_t> out(8u + paddedLen, 0);
    DWORD magic = 0x53484438u;
    DWORD len = SrcDataLen;
    std::memcpy(out.data(), &magic, 4);
    std::memcpy(out.data() + 4, &len, 4);
    std::memcpy(out.data() + 8, pSrcData, SrcDataLen);

    if (ppCompiledShader) {
        *ppCompiledShader = new GL3ShaderBuffer(std::move(out));
    }
    return D3D_OK;
}

HRESULT WINAPI D3DXAssembleShaderFromFileA(LPCSTR pSrcFile, DWORD Flags, LPD3DXBUFFER* ppConstants,
                                           LPD3DXBUFFER* ppCompiledShader, LPD3DXBUFFER* ppCompilationErrors) {
    if (!pSrcFile) return D3DERR_INVALIDCALL;
    std::vector<uint8_t> bytes;
    if (!LoadFileBytes(pSrcFile, bytes)) {
        if (ppCompilationErrors) {
            const char* err = "D3DXAssembleShaderFromFile: failed to open shader file\n";
            std::vector<uint8_t> errBuf(err, err + std::strlen(err) + 1);
            *ppCompilationErrors = new GL3ShaderBuffer(std::move(errBuf));
        }
        return D3DXERR_INVALIDDATA;
    }
    return D3DXAssembleShader(bytes.data(), static_cast<UINT>(bytes.size()), Flags,
                              ppConstants, ppCompiledShader, ppCompilationErrors);
}
