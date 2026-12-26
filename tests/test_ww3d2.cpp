// Command & Conquer: Generals Zero Hour — Linux Native Port
// Phase 5 Wave 2 test: WW3D2, wwshade, and FreeType 2 / Fontconfig rasterization.
// SPDX-License-Identifier: GPL-3.0-only

#include "always.h"
#include "wwmath.h"
#include "ww3d.h"
#include "dx8wrapper.h"
#include "dx8webbrowser.h"
#include "render2d.h"
#include "render2dsentence.h"
#include "texture.h"
#include "surfaceclass.h"
#include "assetmgr.h"
#include "w3d_file.h"
#include "ddsfile.h"
#ifdef CNC_HAVE_WWSHADE
#include "shddefmanager.h"

extern void SHD_Init();
extern void SHD_Shutdown();
#endif

#include <cstdio>
#include <cstdlib>
#include <cstring>

#define CHECK(cond, msg)                                                       \
    do {                                                                       \
        if (!(cond)) {                                                         \
            std::fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__,     \
                         (msg));                                               \
            return 1;                                                          \
        }                                                                      \
    } while (0)

int main()
{
    std::printf("=== WW3D2 + wwshade + FreeType 2 Test ===\n");

    // 1. Verify binary format struct sizes on LP64
    CHECK(sizeof(W3dChunkHeader) == 8, "W3dChunkHeader size == 8");
    CHECK(sizeof(W3dMeshHeader3Struct) == 116, "W3dMeshHeader3Struct size == 116");
    CHECK(sizeof(LegacyDDSURFACEDESC2) == 124, "LegacyDDSURFACEDESC2 size == 124");

    // 2. Initialize WWMath and WW3DAssetManager
    WWMath::Init();
    WW3DAssetManager *asset_mgr = W3DNEW WW3DAssetManager();
    CHECK(asset_mgr != NULL, "WW3DAssetManager created");
    CHECK(WW3DAssetManager::Get_Instance() == asset_mgr, "Asset manager singleton matches");

    // 3. Initialize WW3D in headless mode (hwnd == NULL) and create device
    WW3DErrorType err = WW3D::Init(NULL);
    CHECK(err == WW3D_ERROR_OK, "WW3D::Init(NULL) succeeded");
    CHECK(WW3D::Get_Render_Device_Count() > 0, "At least one render device enumerated");

    err = WW3D::Set_Render_Device(0, 800, 600, 32, 1);
    CHECK(err == WW3D_ERROR_OK, "WW3D::Set_Render_Device(0, 800, 600, 32, 1) succeeded");
    CHECK(DX8Wrapper::_Get_D3D_Device8() != NULL, "DX8Wrapper::_Get_D3D_Device8() != NULL");

    int res_w = 0, res_h = 0, res_bits = 0;
    bool res_windowed = false;
    WW3D::Get_Device_Resolution(res_w, res_h, res_bits, res_windowed);
    CHECK(res_w == 800 && res_h == 600 && res_bits == 32 && res_windowed,
          "Device resolution matches 800x600x32 windowed");

    // 4. Verify DX8WebBrowser Linux stub links and behaves safely
    CHECK(!DX8WebBrowser::Initialize(), "DX8WebBrowser::Initialize returns false on Linux");
    CHECK(!DX8WebBrowser::Is_Browser_Open("test"), "DX8WebBrowser::Is_Browser_Open false");
    DX8WebBrowser::Update();
    DX8WebBrowser::Render(0);
    DX8WebBrowser::Shutdown();

    // 5. TextureClass & SurfaceClass creation, lock, pixel write, unlock
#ifdef CNC_BASE_GENERALS
    const auto one_mip = TextureClass::MIP_LEVELS_1;
#else
    const auto one_mip = MIP_LEVELS_1;
#endif
    TextureClass *tex = W3DNEW TextureClass(64, 64, WW3D_FORMAT_A8R8G8B8, one_mip);
    CHECK(tex != NULL, "TextureClass(64x64 A8R8G8B8) created");
    SurfaceClass::SurfaceDescription texture_desc;
    tex->Get_Level_Description(texture_desc);
    CHECK(texture_desc.Width == 64 && texture_desc.Height == 64, "Texture dimensions 64x64");

    SurfaceClass *surf = tex->Get_Surface_Level(0);
    CHECK(surf != NULL, "TextureClass::Get_Surface_Level(0) returned surface");
    SurfaceClass::SurfaceDescription sdesc;
    surf->Get_Description(sdesc);
    CHECK(sdesc.Width == 64 && sdesc.Height == 64, "Surface description 64x64");

    int pitch = 0;
    void *bits = surf->Lock(&pitch);
    CHECK(bits != NULL && pitch >= 64 * 4, "SurfaceClass::Lock returned valid buffer");
    for (unsigned y = 0; y < 64; ++y) {
        uint32 *row = reinterpret_cast<uint32 *>(static_cast<uint8 *>(bits) + y * pitch);
        for (unsigned x = 0; x < 64; ++x) {
            row[x] = 0xFF3366CCu;
        }
    }
    surf->Unlock();
    REF_PTR_RELEASE(surf);

    // 6. Scene begin / clear / Render2DClass colored & textured quads / end
    DX8Wrapper::Begin_Scene();
    DX8Wrapper::Clear(true, true, Vector3(0.1f, 0.2f, 0.3f));

    Render2DClass::Set_Screen_Resolution(RectClass(0.0f, 0.0f, 800.0f, 600.0f));

    Render2DClass r2d_color;
    r2d_color.Set_Coordinate_Range(RectClass(0.0f, 0.0f, 800.0f, 600.0f));
    r2d_color.Add_Quad(RectClass(10.0f, 10.0f, 120.0f, 80.0f), 0xFFFF0000u);
    r2d_color.Render();

    Render2DClass r2d_tex;
    r2d_tex.Set_Coordinate_Range(RectClass(0.0f, 0.0f, 800.0f, 600.0f));
    r2d_tex.Set_Texture(tex);
    r2d_tex.Add_Quad(RectClass(140.0f, 10.0f, 204.0f, 74.0f),
                     RectClass(0.0f, 0.0f, 1.0f, 1.0f), 0xFFFFFFFFu);
    r2d_tex.Render();

    DX8Wrapper::End_Scene();
    REF_PTR_RELEASE(tex);

    // 7. Real FreeType 2 + Fontconfig font rasterization & Render2DSentenceClass
    FontCharsClass *font = W3DNEW FontCharsClass();
    CHECK(font != NULL, "FontCharsClass allocated");
    font->Initialize_GDI_Font("Arial", 14, false);
    const int char_height = font->Get_Char_Height();
    const int char_width_A = font->Get_Char_Width(L'A');
    const int char_spacing_A = font->Get_Char_Spacing(L'A');
    std::printf("  FreeType FontChars('Arial', 14pt): height=%d, width('A')=%d, spacing('A')=%d\n",
                char_height, char_width_A, char_spacing_A);
    CHECK(char_height > 0, "FreeType CharHeight > 0");
    CHECK(char_width_A > 0, "FreeType Get_Char_Width(L'A') > 0");
    CHECK(char_spacing_A > 0, "FreeType Get_Char_Spacing(L'A') > 0");

    // Verify FreeType actually rasterized non-zero anti-aliased glyph pixels for 'A'
    SurfaceClass *glyph_surf = NEW_REF(SurfaceClass, (128, 128, WW3D_FORMAT_A4R4G4B4));
    CHECK(glyph_surf != NULL, "Glyph test surface created");
    int gpitch = 0;
    uint16 *gbits = static_cast<uint16 *>(glyph_surf->Lock(&gpitch));
    CHECK(gbits != NULL, "Glyph surface locked");
    std::memset(gbits, 0, static_cast<size_t>(gpitch) * 128u);
    font->Blit_Char(L'A', gbits, gpitch, 4, 4);
    int lit_pixels = 0;
    for (int row = 0; row < char_height; ++row) {
        const uint16 *rptr = reinterpret_cast<const uint16 *>(
            reinterpret_cast<const uint8 *>(gbits) + (row + 4) * gpitch);
        for (int col = 0; col < char_width_A; ++col) {
            if ((rptr[col + 4] & 0xF000u) != 0) {
                ++lit_pixels;
            }
        }
    }
    glyph_surf->Unlock();
    REF_PTR_RELEASE(glyph_surf);
    std::printf("  FreeType rasterized 'A' lit pixels: %d\n", lit_pixels);
    CHECK(lit_pixels > 10, "FreeType rasterized real non-empty glyph pixels for 'A'");

    // Test bold larger font (simulating HiDPI / 4K scaling) and Unicode em-dash
    FontCharsClass *font_4k = W3DNEW FontCharsClass();
    font_4k->Initialize_GDI_Font("Arial", 28, true);
    CHECK(font_4k->Get_Char_Height() > char_height, "28pt bold font taller than 14pt regular");
    CHECK(font_4k->Get_Char_Width(L'\u2014') > 0, "Unicode em-dash U+2014 rasterized");
    REF_PTR_RELEASE(font_4k);

    // Build and render a full Unicode sentence with Render2DSentenceClass
    const WCHAR *test_sentence = L"Generals Zero Hour \u2014 4K Ready";
    Render2DSentenceClass sentence;
    sentence.Set_Font(font);
    Vector2 extents = sentence.Get_Text_Extents(test_sentence);
    std::printf("  Sentence extents: %.1f x %.1f\n", extents.X, extents.Y);
    CHECK(extents.X > 50.0f && extents.Y > 0.0f, "Sentence Get_Text_Extents non-zero");

    sentence.Set_Location(Vector2(20.0f, 40.0f));
    sentence.Build_Sentence(test_sentence, NULL, NULL);
    sentence.Draw_Sentence(0xFFFFFFFFu);
    const RectClass &draw_extents = sentence.Get_Draw_Extents();
    CHECK(draw_extents.Width() > 0.0f && draw_extents.Height() > 0.0f,
          "Sentence DrawExtents non-zero");

    DX8Wrapper::Begin_Scene();
    sentence.Render();
    DX8Wrapper::End_Scene();

    sentence.Reset();
    REF_PTR_RELEASE(font);

    // 8. Verify wwshade manager links and initializes cleanly
#ifdef CNC_HAVE_WWSHADE
    SHD_Init();
    SHD_Shutdown();
#endif

    // 9. Clean teardown
    asset_mgr->Free_Assets();
    WW3D::Shutdown();
    delete asset_mgr;
    WWMath::Shutdown();

    std::printf("ALL WW3D2 + wwshade + FreeType 2 CHECKS PASSED!\n");
    return 0;
}
