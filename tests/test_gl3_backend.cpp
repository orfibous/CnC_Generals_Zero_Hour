// Command & Conquer Linux native port — OpenGL 3.3 Core Backend & D3D8Compat unit tests.
// SPDX-License-Identifier: GPL-3.0-only

#include "Platform/GL3RenderBackend.h"
#include <d3d8.h>
#include <d3d8caps.h>
#include <d3d8types.h>
#include <d3dx8.h>
#include <D3dx8core.h>
#include <D3dx8math.h>
#include <D3dx8tex.h>

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <unistd.h>
#include <vector>

namespace {

int g_failures = 0;

#define CHECK(cond)                                                                      \
    do {                                                                                 \
        if (!(cond)) {                                                                   \
            std::fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, #cond);       \
            ++g_failures;                                                                \
        }                                                                                \
    } while (0)

#define CHECK_NEAR(a, b, eps) CHECK(std::fabs((a) - (b)) <= (eps))

void WriteLE16(std::vector<uint8_t>& out, uint16_t v) {
    out.push_back(static_cast<uint8_t>(v & 0xffu));
    out.push_back(static_cast<uint8_t>((v >> 8) & 0xffu));
}

void WriteLE32(std::vector<uint8_t>& out, uint32_t v) {
    out.push_back(static_cast<uint8_t>(v & 0xffu));
    out.push_back(static_cast<uint8_t>((v >> 8) & 0xffu));
    out.push_back(static_cast<uint8_t>((v >> 16) & 0xffu));
    out.push_back(static_cast<uint8_t>((v >> 24) & 0xffu));
}

bool WriteBinaryFile(const std::string& path, const std::vector<uint8_t>& data) {
    FILE* fp = std::fopen(path.c_str(), "wb");
    if (!fp) return false;
    bool ok = std::fwrite(data.data(), 1, data.size(), fp) == data.size();
    std::fclose(fp);
    return ok;
}

std::vector<uint8_t> BuildSyntheticDDS_BGRA(uint32_t w, uint32_t h) {
    std::vector<uint8_t> buf;
    buf.reserve(128 + w * h * 4);
    buf.insert(buf.end(), {'D', 'D', 'S', ' '});
    WriteLE32(buf, 124);                // dwSize
    WriteLE32(buf, 0x00021007u);        // dwFlags (CAPS|HEIGHT|WIDTH|PIXELFORMAT|MIPMAPCOUNT)
    WriteLE32(buf, h);                  // dwHeight
    WriteLE32(buf, w);                  // dwWidth
    WriteLE32(buf, w * 4);              // dwPitchOrLinearSize
    WriteLE32(buf, 0);                  // dwDepth
    WriteLE32(buf, 1);                  // dwMipMapCount
    for (int i = 0; i < 11; ++i) WriteLE32(buf, 0); // dwReserved1
    // DDS_PIXELFORMAT (32 bytes)
    WriteLE32(buf, 32);                 // pf.dwSize
    WriteLE32(buf, 0x41u);              // DDPF_RGB | DDPF_ALPHAPIXELS
    WriteLE32(buf, 0);                  // dwFourCC
    WriteLE32(buf, 32);                 // dwRGBBitCount
    WriteLE32(buf, 0x00ff0000u);        // R mask
    WriteLE32(buf, 0x0000ff00u);        // G mask
    WriteLE32(buf, 0x000000ffu);        // B mask
    WriteLE32(buf, 0xff000000u);        // A mask
    WriteLE32(buf, 0x1000u);            // dwCaps
    WriteLE32(buf, 0); WriteLE32(buf, 0); WriteLE32(buf, 0); WriteLE32(buf, 0);

    // Fill BGRA pixels: red=(200), green=(100), blue=(50), alpha=(240)
    for (uint32_t i = 0; i < w * h; ++i) {
        buf.push_back(50);
        buf.push_back(100);
        buf.push_back(200);
        buf.push_back(240);
    }
    return buf;
}

std::vector<uint8_t> BuildSyntheticDDS_DXT1(uint32_t w, uint32_t h) {
    std::vector<uint8_t> buf;
    buf.insert(buf.end(), {'D', 'D', 'S', ' '});
    WriteLE32(buf, 124);
    WriteLE32(buf, 0x000A1007u);        // CAPS|HEIGHT|WIDTH|PIXELFORMAT|MIPMAPCOUNT|LINEARSIZE
    WriteLE32(buf, h);
    WriteLE32(buf, w);
    UINT lvl0Bytes = ((w + 3) / 4) * ((h + 3) / 4) * 8;
    WriteLE32(buf, lvl0Bytes);
    WriteLE32(buf, 0);
    WriteLE32(buf, 2);                  // 2 mip levels
    for (int i = 0; i < 11; ++i) WriteLE32(buf, 0);
    WriteLE32(buf, 32);
    WriteLE32(buf, 0x4u);               // DDPF_FOURCC
    WriteLE32(buf, D3DFMT_DXT1);
    WriteLE32(buf, 0); WriteLE32(buf, 0); WriteLE32(buf, 0); WriteLE32(buf, 0); WriteLE32(buf, 0);
    WriteLE32(buf, 0x401008u);          // COMPLEX|TEXTURE|MIPMAP
    WriteLE32(buf, 0); WriteLE32(buf, 0); WriteLE32(buf, 0); WriteLE32(buf, 0);

    // Solid red RGB565 (0xF800) > black (0x0000), index 0 for all 16 pixels
    auto pushBlock = [&]() {
        WriteLE16(buf, 0xF800u);
        WriteLE16(buf, 0x0000u);
        WriteLE32(buf, 0x00000000u);
    };
    UINT blocks0 = ((w + 3) / 4) * ((h + 3) / 4);
    for (UINT i = 0; i < blocks0; ++i) pushBlock();
    UINT mw = std::max(1u, w / 2), mh = std::max(1u, h / 2);
    UINT blocks1 = ((mw + 3) / 4) * ((mh + 3) / 4);
    for (UINT i = 0; i < blocks1; ++i) pushBlock();
    return buf;
}

std::vector<uint8_t> BuildSyntheticTGA_32(uint32_t w, uint32_t h) {
    std::vector<uint8_t> buf(18, 0);
    buf[2] = 2; // uncompressed true-color
    buf[12] = static_cast<uint8_t>(w & 0xffu);
    buf[13] = static_cast<uint8_t>((w >> 8) & 0xffu);
    buf[14] = static_cast<uint8_t>(h & 0xffu);
    buf[15] = static_cast<uint8_t>((h >> 8) & 0xffu);
    buf[16] = 32;   // 32-bit BGRA
    buf[17] = 0x28; // top-left origin + 8 alpha bits
    for (uint32_t i = 0; i < w * h; ++i) {
        buf.push_back(10);  // B
        buf.push_back(220); // G
        buf.push_back(30);  // R
        buf.push_back(255); // A
    }
    return buf;
}

std::vector<uint8_t> BuildSyntheticBMP_24(uint32_t w, uint32_t h) {
    uint32_t rowStride = ((w * 3u) + 3u) & ~3u;
    uint32_t imgSize = rowStride * h;
    std::vector<uint8_t> buf;
    buf.push_back('B'); buf.push_back('M');
    WriteLE32(buf, 54 + imgSize);
    WriteLE32(buf, 0);
    WriteLE32(buf, 54);
    WriteLE32(buf, 40);
    WriteLE32(buf, w);
    WriteLE32(buf, h); // bottom-up
    WriteLE16(buf, 1);
    WriteLE16(buf, 24);
    WriteLE32(buf, 0);
    WriteLE32(buf, imgSize);
    WriteLE32(buf, 2835); WriteLE32(buf, 2835); WriteLE32(buf, 0); WriteLE32(buf, 0);
    for (uint32_t y = 0; y < h; ++y) {
        for (uint32_t x = 0; x < w; ++x) {
            buf.push_back(250); // B
            buf.push_back(40);  // G
            buf.push_back(20);  // R
        }
        while ((buf.size() - 54) % rowStride != 0) buf.push_back(0);
    }
    return buf;
}

void TestDeviceCapsAndModes() {
    GL3BackendRegisterDesktopMode(3840, 2160, 120);

    IDirect3D8* d3d = Direct3DCreate8(D3D_SDK_VERSION);
    CHECK(d3d != nullptr);
    CHECK(d3d->GetAdapterCount() == 1);

    D3DADAPTER_IDENTIFIER8 id{};
    CHECK(SUCCEEDED(d3d->GetAdapterIdentifier(D3DADAPTER_DEFAULT, D3DENUM_NO_WHQL_LEVEL, &id)));
    CHECK(std::strlen(id.Description) > 0);

    D3DCAPS8 caps{};
    CHECK(SUCCEEDED(d3d->GetDeviceCaps(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, &caps)));
    CHECK(caps.MaxTextureWidth >= 4096);
    CHECK(caps.MaxSimultaneousTextures >= 8);
    CHECK((caps.DevCaps & D3DDEVCAPS_HWTRANSFORMANDLIGHT) != 0);
    CHECK(caps.VertexShaderVersion >= D3DVS_VERSION(1, 1));
    CHECK(caps.PixelShaderVersion >= D3DPS_VERSION(2, 0));
    CHECK(caps.MaxAnisotropy >= 16);

    UINT modeCount = d3d->GetAdapterModeCount(D3DADAPTER_DEFAULT);
    CHECK(modeCount >= 14);
    bool found1080 = false, found1440 = false, found4K = false;
    for (UINT i = 0; i < modeCount; ++i) {
        D3DDISPLAYMODE m{};
        CHECK(SUCCEEDED(d3d->EnumAdapterModes(D3DADAPTER_DEFAULT, i, &m)));
        if (m.Width == 1920 && m.Height == 1080) found1080 = true;
        if (m.Width == 2560 && m.Height == 1440) found1440 = true;
        if (m.Width == 3840 && m.Height == 2160) found4K = true;
    }
    CHECK(found1080);
    CHECK(found1440);
    CHECK(found4K);

    D3DDISPLAYMODE desktop{};
    CHECK(SUCCEEDED(d3d->GetAdapterDisplayMode(D3DADAPTER_DEFAULT, &desktop)));
    CHECK(desktop.Width == 3840 && desktop.Height == 2160 && desktop.RefreshRate == 120);

    CHECK(SUCCEEDED(d3d->CheckDeviceFormat(0, D3DDEVTYPE_HAL, D3DFMT_X8R8G8B8, 0, D3DRTYPE_TEXTURE, D3DFMT_DXT1)));
    CHECK(SUCCEEDED(d3d->CheckDeviceFormat(0, D3DDEVTYPE_HAL, D3DFMT_X8R8G8B8, 0, D3DRTYPE_TEXTURE, D3DFMT_DXT5)));
    CHECK(SUCCEEDED(d3d->CheckDeviceFormat(0, D3DDEVTYPE_HAL, D3DFMT_X8R8G8B8, D3DUSAGE_RENDERTARGET, D3DRTYPE_TEXTURE, D3DFMT_A8R8G8B8)));
    CHECK(SUCCEEDED(d3d->CheckDeviceFormat(0, D3DDEVTYPE_HAL, D3DFMT_X8R8G8B8, D3DUSAGE_DEPTHSTENCIL, D3DRTYPE_SURFACE, D3DFMT_D24S8)));

    d3d->Release();
}

void TestBuffersFVFAndDraws(IDirect3DDevice8* dev) {
    CHECK(D3DXGetFVFVertexSize(D3DFVF_XYZ) == 12);
    CHECK(D3DXGetFVFVertexSize(D3DFVF_XYZRHW | D3DFVF_DIFFUSE | D3DFVF_TEX1) == 28);
    CHECK(D3DXGetFVFVertexSize(D3DFVF_XYZ | D3DFVF_NORMAL | D3DFVF_DIFFUSE | D3DFVF_TEX2) == 44);
    DWORD fvfTg3 = D3DFVF_XYZ | D3DFVF_NORMAL | D3DFVF_DIFFUSE | D3DFVF_TEX4 |
                   D3DFVF_TEXCOORDSIZE2(0) | D3DFVF_TEXCOORDSIZE3(1) |
                   D3DFVF_TEXCOORDSIZE3(2) | D3DFVF_TEXCOORDSIZE3(3);
    CHECK(D3DXGetFVFVertexSize(fvfTg3) == 12 + 12 + 4 + 8 + 12 + 12 + 12);

    struct Vertex { float x, y, z; DWORD diffuse; float u, v; };
    DWORD fvf = D3DFVF_XYZ | D3DFVF_DIFFUSE | D3DFVF_TEX1;
    CHECK(D3DXGetFVFVertexSize(fvf) == sizeof(Vertex));

    IDirect3DVertexBuffer8* vb = nullptr;
    CHECK(SUCCEEDED(dev->CreateVertexBuffer(sizeof(Vertex) * 4, D3DUSAGE_WRITEONLY, fvf, D3DPOOL_MANAGED, &vb)));
    CHECK(vb != nullptr);
    BYTE* vData = nullptr;
    CHECK(SUCCEEDED(vb->Lock(0, 0, &vData, 0)));
    Vertex verts[4] = {
        {0, 0, 0, 0xffffffffu, 0, 0},
        {1, 0, 0, 0xffffffffu, 1, 0},
        {1, 1, 0, 0xffffffffu, 1, 1},
        {0, 1, 0, 0xffffffffu, 0, 1},
    };
    std::memcpy(vData, verts, sizeof(verts));
    CHECK(SUCCEEDED(vb->Unlock()));

    IDirect3DIndexBuffer8* ib = nullptr;
    CHECK(SUCCEEDED(dev->CreateIndexBuffer(sizeof(uint16_t) * 6, D3DUSAGE_WRITEONLY, D3DFMT_INDEX16, D3DPOOL_MANAGED, &ib)));
    CHECK(ib != nullptr);
    BYTE* iData = nullptr;
    CHECK(SUCCEEDED(ib->Lock(0, 0, &iData, 0)));
    uint16_t indices[6] = {0, 1, 2, 0, 2, 3};
    std::memcpy(iData, indices, sizeof(indices));
    CHECK(SUCCEEDED(ib->Unlock()));

    GL3BackendResetStats();
    CHECK(SUCCEEDED(dev->BeginScene()));
    CHECK(SUCCEEDED(dev->SetVertexShader(fvf)));
    CHECK(SUCCEEDED(dev->SetStreamSource(0, vb, sizeof(Vertex))));
    CHECK(SUCCEEDED(dev->SetIndices(ib, 0)));
    CHECK(SUCCEEDED(dev->DrawIndexedPrimitive(D3DPT_TRIANGLELIST, 0, 4, 0, 2)));
    CHECK(SUCCEEDED(dev->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, verts, sizeof(Vertex))));
    CHECK(SUCCEEDED(dev->EndScene()));

    GL3BackendStats stats{};
    GL3BackendGetStats(&stats);
    CHECK(stats.drawCalls == 2);
    CHECK(stats.trianglesSubmitted == 4);

    dev->SetStreamSource(0, nullptr, 0);
    dev->SetIndices(nullptr, 0);
    ib->Release();
    vb->Release();
}

void TestTexturesSurfacesAndMipmaps(IDirect3DDevice8* dev) {
    // 1. A8R8G8B8 texture with full mip chain + D3DXFilterTexture box filter verification
    IDirect3DTexture8* tex = nullptr;
    CHECK(SUCCEEDED(D3DXCreateTexture(dev, 8, 8, 0, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &tex)));
    CHECK(tex != nullptr);
    CHECK(tex->GetLevelCount() == 4); // 8, 4, 2, 1

    D3DLOCKED_RECT lr{};
    CHECK(SUCCEEDED(tex->LockRect(0, &lr, nullptr, 0)));
    CHECK(lr.Pitch == 32);
    for (int y = 0; y < 8; ++y) {
        auto* row = static_cast<uint32_t*>(static_cast<void*>(static_cast<uint8_t*>(lr.pBits) + y * lr.Pitch));
        for (int x = 0; x < 8; ++x) {
            // Half red (200,0,0), half blue (0,0,100) -> average (100,0,50)
            row[x] = ((x & 1) == 0) ? D3DCOLOR_ARGB(255, 200, 0, 0) : D3DCOLOR_ARGB(255, 0, 0, 100);
        }
    }
    CHECK(SUCCEEDED(tex->UnlockRect(0)));
    CHECK(SUCCEEDED(D3DXFilterTexture(tex, nullptr, 0, D3DX_FILTER_BOX)));

    D3DLOCKED_RECT mip1{};
    CHECK(SUCCEEDED(tex->LockRect(1, &mip1, nullptr, D3DLOCK_READONLY)));
    uint32_t px = *static_cast<uint32_t*>(mip1.pBits);
    uint8_t r = static_cast<uint8_t>((px >> 16) & 0xffu);
    uint8_t g = static_cast<uint8_t>((px >> 8) & 0xffu);
    uint8_t b = static_cast<uint8_t>(px & 0xffu);
    uint8_t a = static_cast<uint8_t>((px >> 24) & 0xffu);
    CHECK(r == 100 && g == 0 && b == 50 && a == 255);
    CHECK(SUCCEEDED(tex->UnlockRect(1)));

    // 2. Format conversion & resize via D3DXLoadSurfaceFromSurface (A8R8G8B8 -> R5G6B5)
    IDirect3DSurface8* srcSurf = nullptr;
    CHECK(SUCCEEDED(tex->GetSurfaceLevel(0, &srcSurf)));
    IDirect3DTexture8* tex565 = nullptr;
    CHECK(SUCCEEDED(dev->CreateTexture(4, 4, 1, 0, D3DFMT_R5G6B5, D3DPOOL_MANAGED, &tex565)));
    IDirect3DSurface8* dstSurf = nullptr;
    CHECK(SUCCEEDED(tex565->GetSurfaceLevel(0, &dstSurf)));
    CHECK(SUCCEEDED(D3DXLoadSurfaceFromSurface(dstSurf, nullptr, nullptr, srcSurf, nullptr, nullptr, D3DX_FILTER_BOX, 0)));

    D3DLOCKED_RECT lr565{};
    CHECK(SUCCEEDED(dstSurf->LockRect(&lr565, nullptr, D3DLOCK_READONLY)));
    uint16_t v565 = *static_cast<uint16_t*>(lr565.pBits);
    uint8_t r5 = static_cast<uint8_t>((v565 >> 11) & 0x1fu);
    uint8_t b5 = static_cast<uint8_t>(v565 & 0x1fu);
    CHECK(r5 >= 11 && r5 <= 13); // ~100/255 * 31
    CHECK(b5 >= 5 && b5 <= 7);   // ~50/255 * 31
    CHECK(SUCCEEDED(dstSurf->UnlockRect()));

    dstSurf->Release();
    tex565->Release();
    srcSurf->Release();
    tex->Release();

    // 3. Compressed textures (DXT1 & DXT5) + Cube + Volume textures
    IDirect3DTexture8* texDxt1 = nullptr;
    IDirect3DTexture8* texDxt5 = nullptr;
    CHECK(SUCCEEDED(dev->CreateTexture(16, 16, 1, 0, D3DFMT_DXT1, D3DPOOL_MANAGED, &texDxt1)));
    CHECK(SUCCEEDED(dev->CreateTexture(16, 16, 1, 0, D3DFMT_DXT5, D3DPOOL_MANAGED, &texDxt5)));
    D3DSURFACE_DESC d1{}, d5{};
    CHECK(SUCCEEDED(texDxt1->GetLevelDesc(0, &d1)));
    CHECK(SUCCEEDED(texDxt5->GetLevelDesc(0, &d5)));
    CHECK(d1.Size == 128);
    CHECK(d5.Size == 256);
    texDxt1->Release();
    texDxt5->Release();

    IDirect3DCubeTexture8* cube = nullptr;
    CHECK(SUCCEEDED(D3DXCreateCubeTexture(dev, 8, 2, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &cube)));
    CHECK(cube && cube->GetLevelCount() == 2);
    cube->Release();

    IDirect3DVolumeTexture8* vol = nullptr;
    CHECK(SUCCEEDED(D3DXCreateVolumeTexture(dev, 4, 4, 4, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &vol)));
    D3DLOCKED_BOX box{};
    CHECK(SUCCEEDED(vol->LockBox(0, &box, nullptr, 0)));
    CHECK(box.RowPitch == 16 && box.SlicePitch == 64 && box.pBits != nullptr);
    CHECK(SUCCEEDED(vol->UnlockBox(0)));
    vol->Release();
}

void TestNativeImageLoaders(IDirect3DDevice8* dev) {
    std::string pid = std::to_string(static_cast<long>(getpid()));
    std::string ddsBgraPath = "/tmp/cnc_test_bgra_" + pid + ".dds";
    std::string ddsDxt1Path = "/tmp/cnc_test_dxt1_" + pid + ".dds";
    std::string tgaPath     = "/tmp/cnc_test_img_" + pid + ".tga";
    std::string bmpPath     = "/tmp/cnc_test_img_" + pid + ".bmp";

    CHECK(WriteBinaryFile(ddsBgraPath, BuildSyntheticDDS_BGRA(4, 4)));
    CHECK(WriteBinaryFile(ddsDxt1Path, BuildSyntheticDDS_DXT1(8, 8)));
    CHECK(WriteBinaryFile(tgaPath, BuildSyntheticTGA_32(4, 4)));
    CHECK(WriteBinaryFile(bmpPath, BuildSyntheticBMP_24(4, 4)));

    // Load BGRA DDS
    IDirect3DTexture8* texBgra = nullptr;
    D3DXIMAGE_INFO info{};
    CHECK(SUCCEEDED(D3DXCreateTextureFromFileExA(
        dev, ddsBgraPath.c_str(), D3DX_DEFAULT, D3DX_DEFAULT, 1, 0,
        D3DFMT_UNKNOWN, D3DPOOL_MANAGED, D3DX_FILTER_BOX, D3DX_FILTER_BOX,
        0, &info, nullptr, &texBgra)));
    CHECK(texBgra != nullptr && info.Width == 4 && info.Height == 4 && info.Format == D3DFMT_A8R8G8B8);
    D3DLOCKED_RECT lr{};
    CHECK(SUCCEEDED(texBgra->LockRect(0, &lr, nullptr, D3DLOCK_READONLY)));
    uint32_t px = *static_cast<uint32_t*>(lr.pBits);
    CHECK(px == D3DCOLOR_ARGB(240, 200, 100, 50));
    texBgra->UnlockRect(0);
    texBgra->Release();

    // Load DXT1 DDS (2 mips) and software-decompress to A8R8G8B8 surface
    IDirect3DTexture8* texDxt = nullptr;
    CHECK(SUCCEEDED(D3DXCreateTextureFromFileExA(
        dev, ddsDxt1Path.c_str(), D3DX_DEFAULT, D3DX_DEFAULT, 0, 0,
        D3DFMT_UNKNOWN, D3DPOOL_MANAGED, D3DX_FILTER_BOX, D3DX_FILTER_BOX,
        0, &info, nullptr, &texDxt)));
    CHECK(texDxt != nullptr && info.Format == D3DFMT_DXT1 && texDxt->GetLevelCount() == 2);

    IDirect3DSurface8* dxtSurf = nullptr;
    IDirect3DSurface8* rgbaSurf = nullptr;
    CHECK(SUCCEEDED(texDxt->GetSurfaceLevel(0, &dxtSurf)));
    CHECK(SUCCEEDED(dev->CreateImageSurface(8, 8, D3DFMT_A8R8G8B8, &rgbaSurf)));
    CHECK(SUCCEEDED(D3DXLoadSurfaceFromSurface(rgbaSurf, nullptr, nullptr, dxtSurf, nullptr, nullptr, D3DX_FILTER_NONE, 0)));
    CHECK(SUCCEEDED(rgbaSurf->LockRect(&lr, nullptr, D3DLOCK_READONLY)));
    px = *static_cast<uint32_t*>(lr.pBits);
    CHECK(((px >> 16) & 0xffu) == 255 && ((px >> 8) & 0xffu) == 0 && (px & 0xffu) == 0);
    rgbaSurf->UnlockRect();
    rgbaSurf->Release();
    dxtSurf->Release();
    texDxt->Release();

    // Load TGA via D3DXLoadSurfaceFromFile
    IDirect3DSurface8* tgaSurf = nullptr;
    CHECK(SUCCEEDED(dev->CreateImageSurface(4, 4, D3DFMT_A8R8G8B8, &tgaSurf)));
    CHECK(SUCCEEDED(D3DXLoadSurfaceFromFile(tgaSurf, nullptr, nullptr, tgaPath.c_str(), nullptr, D3DX_FILTER_NONE, 0, &info)));
    CHECK(info.ImageFileFormat == D3DXIFF_TGA);
    CHECK(SUCCEEDED(tgaSurf->LockRect(&lr, nullptr, D3DLOCK_READONLY)));
    CHECK(*static_cast<uint32_t*>(lr.pBits) == D3DCOLOR_ARGB(255, 30, 220, 10));
    tgaSurf->UnlockRect();
    tgaSurf->Release();

    // Load BMP via D3DXCreateSurfaceFromFile
    IDirect3DSurface8* bmpSurf = nullptr;
    CHECK(SUCCEEDED(D3DXCreateSurfaceFromFile(dev, bmpPath.c_str(), D3DFMT_A8R8G8B8, &bmpSurf, &info)));
    CHECK(bmpSurf != nullptr && info.ImageFileFormat == D3DXIFF_BMP);
    CHECK(SUCCEEDED(bmpSurf->LockRect(&lr, nullptr, D3DLOCK_READONLY)));
    CHECK(*static_cast<uint32_t*>(lr.pBits) == D3DCOLOR_ARGB(255, 20, 40, 250));
    bmpSurf->UnlockRect();
    bmpSurf->Release();

    std::remove(ddsBgraPath.c_str());
    std::remove(ddsDxt1Path.c_str());
    std::remove(tgaPath.c_str());
    std::remove(bmpPath.c_str());
}

void TestD3DXMath() {
    D3DXMATRIX t, s, r, m, inv, prod;
    D3DXMatrixTranslation(&t, 10.0f, -5.0f, 3.0f);
    D3DXMatrixScaling(&s, 2.0f, 3.0f, 4.0f);
    D3DXMatrixRotationZ(&r, D3DX_PI * 0.5f);

    D3DXMatrixMultiply(&m, &s, &r);
    m = m * t;

    float det = 0.0f;
    CHECK(D3DXMatrixInverse(&inv, &det, &m) != nullptr);
    CHECK_NEAR(det, 24.0f, 1e-4f);

    D3DXMatrixMultiply(&prod, &m, &inv);
    for (int row = 0; row < 4; ++row) {
        for (int col = 0; col < 4; ++col) {
            CHECK_NEAR(prod(row, col), (row == col) ? 1.0f : 0.0f, 1e-4f);
        }
    }

    D3DXMATRIX tr = m;
    D3DXMatrixTranspose(&tr, &tr); // in-place aliasing test
    CHECK_NEAR(tr(0, 3), m(3, 0), 1e-5f);
    CHECK_NEAR(tr(3, 0), m(0, 3), 1e-5f);

    D3DXVECTOR3 v(1.0f, 2.0f, 3.0f);
    D3DXVECTOR4 tv;
    D3DXVec3Transform(&tv, &v, &t);
    CHECK_NEAR(tv.x, 11.0f, 1e-5f);
    CHECK_NEAR(tv.y, -3.0f, 1e-5f);
    CHECK_NEAR(tv.z, 6.0f, 1e-5f);
    CHECK_NEAR(tv.w, 1.0f, 1e-5f);
}

void TestRenderTargetsStateAndShaders(IDirect3DDevice8* dev) {
    // Render target & depth stencil switch
    IDirect3DSurface8* oldRT = nullptr;
    IDirect3DSurface8* oldDS = nullptr;
    CHECK(SUCCEEDED(dev->GetRenderTarget(&oldRT)));
    CHECK(SUCCEEDED(dev->GetDepthStencilSurface(&oldDS)));

    IDirect3DSurface8* newRT = nullptr;
    IDirect3DSurface8* newDS = nullptr;
    CHECK(SUCCEEDED(dev->CreateRenderTarget(256, 256, D3DFMT_A8R8G8B8, D3DMULTISAMPLE_NONE, TRUE, &newRT)));
    CHECK(SUCCEEDED(dev->CreateDepthStencilSurface(256, 256, D3DFMT_D24S8, D3DMULTISAMPLE_NONE, &newDS)));
    CHECK(SUCCEEDED(dev->SetRenderTarget(newRT, newDS)));

    IDirect3DSurface8* curRT = nullptr;
    CHECK(SUCCEEDED(dev->GetRenderTarget(&curRT)));
    CHECK(curRT == newRT);
    curRT->Release();

    CHECK(SUCCEEDED(dev->SetRenderTarget(oldRT, oldDS)));
    newRT->Release();
    newDS->Release();
    oldRT->Release();
    oldDS->Release();

    // State round-trip
    CHECK(SUCCEEDED(dev->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE)));
    CHECK(SUCCEEDED(dev->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA)));
    DWORD val = 0;
    CHECK(SUCCEEDED(dev->GetRenderState(D3DRS_ALPHABLENDENABLE, &val)) && val == TRUE);
    CHECK(SUCCEEDED(dev->GetRenderState(D3DRS_SRCBLEND, &val)) && val == D3DBLEND_SRCALPHA);

    CHECK(SUCCEEDED(dev->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_MODULATE2X)));
    CHECK(SUCCEEDED(dev->GetTextureStageState(0, D3DTSS_COLOROP, &val)) && val == D3DTOP_MODULATE2X);

    D3DXMATRIX world;
    D3DXMatrixTranslation(&world, 7.0f, 8.0f, 9.0f);
    CHECK(SUCCEEDED(dev->SetTransform(D3DTS_WORLD, &world)));
    D3DMATRIX gotWorld{};
    CHECK(SUCCEEDED(dev->GetTransform(D3DTS_WORLD, &gotWorld)));
    CHECK_NEAR(gotWorld._41, 7.0f, 1e-5f);
    CHECK_NEAR(gotWorld._43, 9.0f, 1e-5f);

    D3DVIEWPORT8 vp{10, 20, 640, 480, 0.0f, 1.0f}, gotVp{};
    CHECK(SUCCEEDED(dev->SetViewport(&vp)));
    CHECK(SUCCEEDED(dev->GetViewport(&gotVp)));
    CHECK(gotVp.X == 10 && gotVp.Y == 20 && gotVp.Width == 640 && gotVp.Height == 480);

    D3DLIGHT8 light{}, gotLight{};
    light.Type = D3DLIGHT_DIRECTIONAL;
    light.Diffuse = {1.0f, 0.9f, 0.8f, 1.0f};
    light.Direction = {0.0f, -1.0f, 0.0f};
    CHECK(SUCCEEDED(dev->SetLight(0, &light)));
    CHECK(SUCCEEDED(dev->LightEnable(0, TRUE)));
    CHECK(SUCCEEDED(dev->GetLight(0, &gotLight)));
    CHECK(gotLight.Type == D3DLIGHT_DIRECTIONAL);
    CHECK_NEAR(gotLight.Diffuse.g, 0.9f, 1e-5f);
    BOOL lightEn = FALSE;
    CHECK(SUCCEEDED(dev->GetLightEnable(0, &lightEn)) && lightEn == TRUE);

    D3DMATERIAL8 mat{}, gotMat{};
    mat.Diffuse = {0.5f, 0.6f, 0.7f, 1.0f};
    mat.Power = 32.0f;
    CHECK(SUCCEEDED(dev->SetMaterial(&mat)));
    CHECK(SUCCEEDED(dev->GetMaterial(&gotMat)));
    CHECK_NEAR(gotMat.Power, 32.0f, 1e-5f);

    // Shader assembly, creation, constants & deletion
    const char* vsSrc = "vs.1.1\nm4x4 oPos, v0, c0\n";
    const char* psSrc = "ps.1.1\ntex t0\nmov r0, t0\n";
    LPD3DXBUFFER vsBuf = nullptr;
    LPD3DXBUFFER psBuf = nullptr;
    CHECK(SUCCEEDED(D3DXAssembleShader(vsSrc, static_cast<UINT>(std::strlen(vsSrc)), 0, nullptr, &vsBuf, nullptr)));
    CHECK(SUCCEEDED(D3DXAssembleShader(psSrc, static_cast<UINT>(std::strlen(psSrc)), 0, nullptr, &psBuf, nullptr)));
    CHECK(vsBuf != nullptr && vsBuf->GetBufferPointer() != nullptr && vsBuf->GetBufferSize() > 8);
    CHECK(psBuf != nullptr && psBuf->GetBufferPointer() != nullptr && psBuf->GetBufferSize() > 8);

    DWORD decl[] = {
        D3DVSD_STREAM(0),
        D3DVSD_REG(0, D3DVSDT_FLOAT3),
        D3DVSD_REG(1, D3DVSDT_D3DCOLOR),
        D3DVSD_END()
    };
    DWORD vsHandle = 0, psHandle = 0, activeHandle = 0;
    CHECK(SUCCEEDED(dev->CreateVertexShader(decl, static_cast<const DWORD*>(vsBuf->GetBufferPointer()), &vsHandle, 0)));
    CHECK((vsHandle & 1u) == 1u); // Never collides with FVF bits
    CHECK(SUCCEEDED(dev->SetVertexShader(vsHandle)));
    CHECK(SUCCEEDED(dev->GetVertexShader(&activeHandle)) && activeHandle == vsHandle);

    D3DXVECTOR4 cIn(1.0f, 2.0f, 3.0f, 4.0f), cOut(0, 0, 0, 0);
    CHECK(SUCCEEDED(dev->SetVertexShaderConstant(4, &cIn, 1)));
    CHECK(SUCCEEDED(dev->GetVertexShaderConstant(4, &cOut, 1)));
    CHECK_NEAR(cOut.x, 1.0f, 1e-5f);
    CHECK_NEAR(cOut.w, 4.0f, 1e-5f);

    CHECK(SUCCEEDED(dev->CreatePixelShader(static_cast<const DWORD*>(psBuf->GetBufferPointer()), &psHandle)));
    CHECK(SUCCEEDED(dev->SetPixelShader(psHandle)));
    CHECK(SUCCEEDED(dev->SetPixelShaderConstant(1, &cIn, 1)));
    cOut = D3DXVECTOR4(0, 0, 0, 0);
    CHECK(SUCCEEDED(dev->GetPixelShaderConstant(1, &cOut, 1)));
    CHECK_NEAR(cOut.y, 2.0f, 1e-5f);

    CHECK(SUCCEEDED(dev->DeleteVertexShader(vsHandle)));
    CHECK(SUCCEEDED(dev->DeletePixelShader(psHandle)));
    vsBuf->Release();
    psBuf->Release();

    char errStr[128] = {};
    CHECK(SUCCEEDED(D3DXGetErrorStringA(D3DERR_DEVICELOST, errStr, sizeof(errStr))));
    CHECK(std::strstr(errStr, "D3DERR_DEVICELOST") != nullptr);
}

} // namespace

int main() {
    TestDeviceCapsAndModes();
    TestD3DXMath();

    IDirect3D8* d3d = Direct3DCreate8(D3D_SDK_VERSION);
    CHECK(d3d != nullptr);

    D3DPRESENT_PARAMETERS pp{};
    pp.BackBufferWidth = 1280;
    pp.BackBufferHeight = 720;
    pp.BackBufferFormat = D3DFMT_X8R8G8B8;
    pp.BackBufferCount = 1;
    pp.SwapEffect = D3DSWAPEFFECT_DISCARD;
    pp.Windowed = TRUE;
    pp.EnableAutoDepthStencil = TRUE;
    pp.AutoDepthStencilFormat = D3DFMT_D24S8;

    IDirect3DDevice8* dev = nullptr;
    CHECK(SUCCEEDED(d3d->CreateDevice(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, nullptr,
                                      D3DCREATE_MIXED_VERTEXPROCESSING, &pp, &dev)));
    CHECK(dev != nullptr);

    TestBuffersFVFAndDraws(dev);
    TestTexturesSurfacesAndMipmaps(dev);
    TestNativeImageLoaders(dev);
    TestRenderTargetsStateAndShaders(dev);

    dev->Release();
    d3d->Release();

    if (g_failures == 0) {
        std::printf("PASS: cnc_test_gl3_backend (all OpenGL 3.3 Core & D3D8Compat checks passed)\n");
        return 0;
    }
    std::fprintf(stderr, "FAIL: %d failure(s) in cnc_test_gl3_backend\n", g_failures);
    return 1;
}
