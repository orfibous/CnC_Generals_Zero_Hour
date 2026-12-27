// Command & Conquer: Generals Zero Hour — Linux Native Port
// Phase 7 Exit Gate Test: Native 4K / Widescreen Support & Modern Graphics Settings.
// SPDX-License-Identifier: GPL-3.0-only

#include "PreRTS.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <set>
#include <string>
#include <unistd.h>
#include <utility>

#include "Common/GameLOD.h"
#include "Common/GameMemory.h"
#include "Common/GlobalData.h"
#include "Common/NameKeyGenerator.h"
#include "Common/UserPreferences.h"
#include "GameClient/GlobalLanguage.h"
#include "Platform/GL3RenderBackend.h"
#include "W3DDevice/GameClient/W3DDisplay.h"
#include "W3DDevice/GameClient/W3DMouse.h"
#include "W3DDevice/GameClient/W3DShaderManager.h"
#include "W3DDevice/GameClient/W3DView.h"
#include "WW3D2/render2dsentence.h"
#include "WW3D2/ww3d.h"
#include "WWMath/wwmath.h"

// Entry-point globals referenced by GameEngine when LinuxMain entry point is not linked.
const Char *g_strFile = "/tmp/cnc-zh-phase7-nonexistent.str";
const Char *g_csfFile = "/tmp/cnc-zh-phase7-nonexistent.csf";
static char s_testAppPrefix[] = "";
char *gAppPrefix = s_testAppPrefix;
HWND ApplicationHWnd = NULL;
HINSTANCE ApplicationHInstance = NULL;

#define CHECK(cond, msg)                                                       \
	do {                                                                       \
		if (!(cond)) {                                                         \
			std::fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__,     \
			             (msg));                                               \
			return 1;                                                          \
		}                                                                      \
	} while (0)

struct TempDirGuard {
	std::filesystem::path path;
	~TempDirGuard() {
		if (!path.empty()) {
			std::error_code ec;
			std::filesystem::remove_all(path, ec);
		}
	}
};

int main()
{
	std::printf("=== Phase 7: 4K / Widescreen & Modern Graphics Settings Test ===\n");

	// Isolate XDG_DATA_HOME into a fresh temporary directory cleaned up on exit.
	char tmpl[] = "/tmp/cnc-zh-phase7-XXXXXX";
	char *created = ::mkdtemp(tmpl);
	CHECK(created != NULL, "mkdtemp created isolated XDG_DATA_HOME");
	TempDirGuard tmpGuard{std::filesystem::path(created)};
	::setenv("XDG_DATA_HOME", created, 1);

	initMemoryManager();

	TheNameKeyGenerator = NEW NameKeyGenerator;
	TheNameKeyGenerator->init();

	TheWritableGlobalData = NEW GlobalData;
	CHECK(TheGlobalData->getPath_UserData().startsWith(created),
	      "Preferences use the isolated XDG_DATA_HOME before INI loading");

	// -------------------------------------------------------------------------
	// 1. W3DDisplay mode enumeration (4:3 + 16:9 + 1440p + 4K, deduplicated)
	// -------------------------------------------------------------------------
	WWMath::Init();
	CHECK(WW3D::Init(NULL) == WW3D_ERROR_OK, "WW3D::Init(NULL) succeeded");

	W3DDisplay *display = NEW W3DDisplay;
	CHECK(display != NULL, "W3DDisplay allocated");

	const Int modeCount = display->getDisplayModeCount();
	CHECK(modeCount >= 9, "W3DDisplay::getDisplayModeCount() enumerates >= 9 modes");

	std::set<std::pair<Int, Int>> seenModes;
	bool found800x600 = false;
	bool found1024x768 = false;
	bool found1280x960 = false;
	bool found1080p = false;
	bool found1440p = false;
	bool found4K = false;

	for (Int i = 0; i < modeCount; ++i) {
		Int xres = 0, yres = 0, bitDepth = 0;
		display->getDisplayModeDescription(i, &xres, &yres, &bitDepth);
		CHECK(xres >= 800 && yres >= 600 && bitDepth >= 24,
		      "Enumerated display mode meets >=800x600x24 minimum");
		CHECK(seenModes.insert({xres, yres}).second,
		      "Display modes are cleanly deduplicated by WxH");

		if (xres == 800 && yres == 600) found800x600 = true;
		if (xres == 1024 && yres == 768) found1024x768 = true;
		if (xres == 1280 && yres == 960) found1280x960 = true;
		if (xres == 1920 && yres == 1080) found1080p = true;
		if (xres == 2560 && yres == 1440) found1440p = true;
		if (xres == 3840 && yres == 2160) found4K = true;
	}
	CHECK(found800x600, "800x600 (4:3) enumerated");
	CHECK(found1024x768, "1024x768 (4:3) enumerated");
	CHECK(found1280x960, "1280x960 (4:3) enumerated");
	CHECK(found1080p, "1920x1080 (16:9) enumerated");
	CHECK(found1440p, "2560x1440 (16:9) enumerated");
	CHECK(found4K, "3840x2160 (4K 16:9) enumerated");
	std::printf("  [OK] W3DDisplay enumerated %d unique modes (800x600 .. 3840x2160)\n", modeCount);

	// -------------------------------------------------------------------------
	// 2. W3DView Hor+ horizontal FOV math (4:3, 16:9, 4K, 21:9)
	// -------------------------------------------------------------------------
	const Real base50Rad = DEG_TO_RADF(50.0f);
	const double baseVertHalfTan = std::tan(static_cast<double>(base50Rad) * 0.5) / (4.0 / 3.0);

	const Real fov4x3 = W3DView::computeHorPlusHorizontalFOV(base50Rad, 800, 600);
	CHECK(std::fabs(static_cast<double>(fov4x3) - static_cast<double>(base50Rad)) < 1e-6,
	      "800x600 (4:3) preserves exact 50 deg base FOV");

	const Real fov1080p = W3DView::computeHorPlusHorizontalFOV(base50Rad, 1920, 1080);
	CHECK(fov1080p > base50Rad, "1920x1080 (16:9) horizontal FOV is strictly wider than 4:3");
	const double vert1080p = std::tan(static_cast<double>(fov1080p) * 0.5) / (1920.0 / 1080.0);
	CHECK(std::fabs(vert1080p - baseVertHalfTan) < 1e-5,
	      "1920x1080 preserves exact 4:3 vertical FOV within 1e-5");

	const Real fov4K = W3DView::computeHorPlusHorizontalFOV(base50Rad, 3840, 2160);
	CHECK(std::fabs(static_cast<double>(fov4K) - static_cast<double>(fov1080p)) < 1e-6,
	      "3840x2160 (16:9) matches 1920x1080 Hor+ FOV");
	const double vert4K = std::tan(static_cast<double>(fov4K) * 0.5) / (3840.0 / 2160.0);
	CHECK(std::fabs(vert4K - baseVertHalfTan) < 1e-5,
	      "3840x2160 preserves exact 4:3 vertical FOV within 1e-5");

	const Real fov21x9 = W3DView::computeHorPlusHorizontalFOV(base50Rad, 3440, 1440);
	CHECK(fov21x9 > fov1080p, "3440x1440 (21:9) horizontal FOV is wider than 16:9");
	const double vert21x9 = std::tan(static_cast<double>(fov21x9) * 0.5) / (3440.0 / 1440.0);
	CHECK(std::fabs(vert21x9 - baseVertHalfTan) < 1e-5,
	      "3440x1440 (21:9) preserves exact 4:3 vertical FOV within 1e-5");
	std::printf("  [OK] Hor+ FOV: 4:3=%.2f deg, 16:9/4K=%.2f deg, 21:9=%.2f deg\n",
	            fov4x3 * 180.0f / PI, fov4K * 180.0f / PI, fov21x9 * 180.0f / PI);

	// -------------------------------------------------------------------------
	// 3. GlobalLanguage::adjustFontSize() vertical HiDPI scaling (no 2.0x cap)
	// -------------------------------------------------------------------------
	{
		GlobalLanguage lang;
		TheWritableGlobalData->m_uiScale = 0.0f;

		TheWritableGlobalData->m_xResolution = 800;
		TheWritableGlobalData->m_yResolution = 600;
		CHECK(lang.adjustFontSize(10) == 10, "800x600: 10pt -> 10pt");

		TheWritableGlobalData->m_xResolution = 1920;
		TheWritableGlobalData->m_yResolution = 1080;
		CHECK(lang.adjustFontSize(10) == 18, "1920x1080: 10pt -> 18pt");

		TheWritableGlobalData->m_xResolution = 2560;
		TheWritableGlobalData->m_yResolution = 1440;
		CHECK(lang.adjustFontSize(10) == 24, "2560x1440: 10pt -> 24pt");

		TheWritableGlobalData->m_xResolution = 3840;
		TheWritableGlobalData->m_yResolution = 2160;
		CHECK(lang.adjustFontSize(10) == 36, "3840x2160: 10pt -> 36pt (no 2.0x cap)");

		// Ultrawide 3440x1440 matches 2560x1440 vertical scaling (no horizontal distortion)
		TheWritableGlobalData->m_xResolution = 3440;
		TheWritableGlobalData->m_yResolution = 1440;
		CHECK(lang.adjustFontSize(10) == 24, "3440x1440 ultrawide: 10pt -> 24pt");

		// Explicit UI scale multiplier
		TheWritableGlobalData->m_xResolution = 1920;
		TheWritableGlobalData->m_yResolution = 1080;
		TheWritableGlobalData->m_uiScale = 1.25f;
		CHECK(lang.adjustFontSize(10) == 22, "1920x1080 with 1.25x UI scale: 10pt -> 22pt");
		TheWritableGlobalData->m_uiScale = 0.0f;
		std::printf("  [OK] GlobalLanguage::adjustFontSize scales cleanly (600p->10, 1080p->18, 1440p->24, 4K->36)\n");
	}

	// -------------------------------------------------------------------------
	// 4. 4K FreeType glyph rasterization & high-DPI atlas allocation (up to 2048)
	// -------------------------------------------------------------------------
	CHECK(WW3D::Set_Render_Device(0, 3840, 2160, 32, true, true) == WW3D_ERROR_OK,
	      "WW3D::Set_Render_Device(3840x2160) succeeded in headless mode");
	Render2DClass::Set_Screen_Resolution(RectClass(0, 0, 3840, 2160));

	{
		FontCharsClass *font4K = W3DNEW FontCharsClass();
		font4K->Initialize_GDI_Font("Arial", 36, false);
		CHECK(font4K->Get_Char_Height() >= 36, "36pt FreeType font has CharHeight >= 36px");

		Render2DSentenceClass sentence;
		sentence.Set_Font(font4K);
		const WCHAR *sample4KText =
			L"Command & Conquer: Generals Zero Hour - Native 4K UHD Typography Atlas Test 0123456789 "
			L"ABCDEFGHIJKLMNOPQRSTUVWXYZ abcdefghijklmnopqrstuvwxyz";
		Vector2 extents = sentence.Get_Text_Extents(sample4KText);
		CHECK(extents.X > 500.0f && extents.Y >= 36.0f, "4K 36pt text extents are crisp and non-zero");

		sentence.Build_Sentence(sample4KText, NULL, NULL);
		const int atlasSize = sentence.Get_Current_Texture_Size();
		CHECK(atlasSize >= 512 && atlasSize <= 2048,
		      "4K sentence allocates a large HiDPI glyph atlas page (512..2048)");
		sentence.Draw_Sentence(0xFFFFFFFF);
		sentence.Reset();
		REF_PTR_RELEASE(font4K);
		std::printf("  [OK] 4K 36pt FreeType font rasterized cleanly into %dx%d glyph atlas\n",
		            atlasSize, atlasSize);
	}

	// -------------------------------------------------------------------------
	// 5. OptionPreferences defaults, persistence & reload in isolated /tmp
	// -------------------------------------------------------------------------
	{
		OptionPreferences defaults;
		CHECK(defaults.getDisplayMode() == 0, "Default DisplayMode on Linux is 0 (Borderless)");
		CHECK(defaults.getMonitorIndex() == 0, "Default MonitorIndex is 0");
		CHECK(std::fabs(defaults.getUIScale()) < 1e-6f, "Default UIScale is 0.0f (Auto)");
		CHECK(defaults.getAnisotropicFiltering() == 16, "Default AnisotropicFiltering on Linux is 16");
		CHECK(defaults.getVSyncMode() == 1, "Default VSync is 1 (On)");
		CHECK(defaults.getShadowTargetScale() == 2, "Default ShadowTargetScale on Linux is 2");
		CHECK(defaults.getAntiAliasingValue() == 0, "Default AntiAliasing is 0 (Off)");

		defaults.setDisplayMode(2);
		defaults.setMonitorIndex(1);
		defaults.setUIScale(1.5f);
		defaults.setAnisotropicFiltering(8);
		defaults.setVSyncMode(2);
		defaults.setShadowTargetScale(4);
		defaults.setAntiAliasingValue(4);
		CHECK(defaults.write(), "OptionPreferences::write() persisted Options.ini in /tmp");
	}
	{
		OptionPreferences reloaded;
		CHECK(reloaded.getDisplayMode() == 2, "Reloaded DisplayMode == 2 (Windowed)");
		CHECK(reloaded.getMonitorIndex() == 1, "Reloaded MonitorIndex == 1");
		CHECK(std::fabs(reloaded.getUIScale() - 1.5f) < 1e-4f, "Reloaded UIScale == 1.5");
		CHECK(reloaded.getAnisotropicFiltering() == 8, "Reloaded AnisotropicFiltering == 8");
		CHECK(reloaded.getVSyncMode() == 2, "Reloaded VSync == 2 (Adaptive)");
		CHECK(reloaded.getShadowTargetScale() == 4, "Reloaded ShadowTargetScale == 4");
		CHECK(reloaded.getAntiAliasingValue() == 4, "Reloaded AntiAliasing == 4 (4x MSAA)");
	}
	std::printf("  [OK] OptionPreferences defaults, persistence & reload verified in %s\n", created);

	// -------------------------------------------------------------------------
	// 6. Modern Hardware LOD Detection (GameLODManager)
	// -------------------------------------------------------------------------
	TheGameLODManager = NEW GameLODManager;
	const StaticGameLODLevel detectedLOD = TheGameLODManager->findStaticLODLevel();
	CHECK(detectedLOD == STATIC_GAME_LOD_HIGH,
	      "GameLODManager::findStaticLODLevel() classifies modern Linux hardware as HIGH");
	CHECK(TheGameLODManager->getCurrentTextureReduction() == 0,
	      "Modern Linux hardware has getCurrentTextureReduction() == 0");
	CHECK(TheGameLODManager->getRecommendedTextureReduction() == 0,
	      "Modern Linux hardware has getRecommendedTextureReduction() == 0");
	delete TheGameLODManager;
	TheGameLODManager = NULL;
	std::printf("  [OK] GameLODManager detected STATIC_GAME_LOD_HIGH with TextureReduction=0\n");

	// -------------------------------------------------------------------------
	// 7. GL3RenderBackend modern config round-trip & W3DDisplay sync
	// -------------------------------------------------------------------------
	GL3ModernConfig setCfg{};
	setCfg.maxAnisotropy = 8;
	setCfg.msaaSamples = 4;
	setCfg.vsyncMode = GL3_VSYNC_ADAPTIVE;
	setCfg.shadowTargetScale = 4;
	setCfg.displayMode = GL3_DISPLAY_WINDOWED;
	setCfg.monitorIndex = 1;
	setCfg.uiScale = 1.5f;
	setCfg.allowNon4x3Modes = TRUE;
	GL3BackendSetModernConfig(&setCfg);

	GL3ModernConfig gotCfg{};
	GL3BackendGetModernConfig(&gotCfg);
	CHECK(gotCfg.maxAnisotropy == 8, "GL3ModernConfig maxAnisotropy round-trip");
	CHECK(gotCfg.msaaSamples == 4, "GL3ModernConfig msaaSamples round-trip");
	CHECK(gotCfg.vsyncMode == GL3_VSYNC_ADAPTIVE, "GL3ModernConfig vsyncMode round-trip");
	CHECK(gotCfg.shadowTargetScale == 4, "GL3ModernConfig shadowTargetScale round-trip");
	CHECK(gotCfg.displayMode == GL3_DISPLAY_WINDOWED, "GL3ModernConfig displayMode round-trip");
	CHECK(gotCfg.monitorIndex == 1, "GL3ModernConfig monitorIndex round-trip");
	CHECK(std::fabs(gotCfg.uiScale - 1.5f) < 1e-5f, "GL3ModernConfig uiScale round-trip");
	CHECK(gotCfg.allowNon4x3Modes == TRUE, "GL3ModernConfig allowNon4x3Modes round-trip");

	// Verify W3DDisplay::syncModernBackendConfig pushes GlobalData settings cleanly
	TheWritableGlobalData->m_anisotropicFiltering = 16;
	TheWritableGlobalData->m_antiAliasBoxValue = 8;
	TheWritableGlobalData->m_vsyncMode = 1;
	TheWritableGlobalData->m_shadowTargetScale = 2;
	TheWritableGlobalData->m_displayMode = 0;
	TheWritableGlobalData->m_monitorIndex = 0;
	TheWritableGlobalData->m_uiScale = 0.0f;
	W3DDisplay::syncModernBackendConfig();

	GL3ModernConfig syncedCfg{};
	GL3BackendGetModernConfig(&syncedCfg);
	CHECK(syncedCfg.maxAnisotropy == 16 && syncedCfg.msaaSamples == 8 &&
	      syncedCfg.vsyncMode == GL3_VSYNC_ON && syncedCfg.shadowTargetScale == 2 &&
	      syncedCfg.displayMode == GL3_DISPLAY_BORDERLESS,
	      "W3DDisplay::syncModernBackendConfig propagates GlobalData into GL3RenderBackend");

	// Verify offscreen render target scaling & HiDPI cursor scale helpers
	Int rtW = 0, rtH = 0;
	TheWritableGlobalData->m_shadowTargetScale = 1;
	W3DShaderManager::computeScaledRenderTargetSize(512, 512, rtW, rtH);
	CHECK(rtW == 512 && rtH == 512, "ShadowTargetScale=1 preserves 512x512 target");
	TheWritableGlobalData->m_shadowTargetScale = 4;
	W3DShaderManager::computeScaledRenderTargetSize(512, 512, rtW, rtH);
	CHECK(rtW == 2048 && rtH == 2048, "ShadowTargetScale=4 scales 512x512 -> 2048x2048");

	TheWritableGlobalData->m_yResolution = 2160;
	TheWritableGlobalData->m_uiScale = 0.0f;
	const Real cursorScale4K = W3DMouse::getCursorScale();
	CHECK(std::fabs(cursorScale4K - 3.6f) < 1e-4f, "W3DMouse::getCursorScale() returns 3.6x at 4K");
	std::printf("  [OK] GL3ModernConfig round-trip, target scaling & HiDPI cursor scale verified\n");

	// Clean teardown
	delete display;
	display = NULL;
	delete TheWritableGlobalData;
	TheWritableGlobalData = NULL;
	delete TheNameKeyGenerator;
	TheNameKeyGenerator = NULL;
	shutdownMemoryManager();

	std::printf("=== Phase 7 Test PASSED ===\n");
	return 0;
}
