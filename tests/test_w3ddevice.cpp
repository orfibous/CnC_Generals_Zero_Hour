// Command & Conquer: Generals Zero Hour — Linux Native Port
// Phase 5 Wave 3 Exit Gate Test: W3DDevice factories, W3DLinuxGameEngine,
// W3DFunctionLexicon, W3DModuleFactory, W3DThingFactory, and W3DDisplay mode enumeration.
// SPDX-License-Identifier: GPL-3.0-only

#include "PreRTS.h"

#include <cstdio>
#include <cstdlib>

#include "Common/GameEngine.h"
#include "Common/GameMemory.h"
#include "Common/NameKeyGenerator.h"
#include "LinuxDevice/Common/W3DLinuxGameEngine.h"
#include "W3DDevice/Common/W3DFunctionLexicon.h"
#include "W3DDevice/Common/W3DModuleFactory.h"
#include "W3DDevice/Common/W3DThingFactory.h"
#include "W3DDevice/GameClient/W3DDisplay.h"
#include "WW3D2/ww3d.h"
#include "WWMath/wwmath.h"

// Entry-point globals referenced by GameEngine when LinuxMain entry point is not linked.
const Char *g_strFile = "/tmp/cnc-zh-phase5-nonexistent.str";
const Char *g_csfFile = "/tmp/cnc-zh-phase5-nonexistent.csf";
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

int main()
{
	std::printf("=== Phase 5 Wave 3: W3DDevice Integration Test ===\n");

	initMemoryManager();

	// 1. CreateGameEngine() -> W3DLinuxGameEngine
	GameEngine *engine = CreateGameEngine();
	CHECK(engine != NULL, "CreateGameEngine() returned non-null");
	W3DLinuxGameEngine *w3dEngine = dynamic_cast<W3DLinuxGameEngine *>(engine);
	CHECK(w3dEngine != NULL, "CreateGameEngine() returned W3DLinuxGameEngine instance");
	delete engine;
	engine = NULL;
	std::printf("  [OK] CreateGameEngine() -> W3DLinuxGameEngine\n");

	TheNameKeyGenerator = NEW NameKeyGenerator;
	TheNameKeyGenerator->init();

	// 2. W3DModuleFactory registers all W3D draw modules
	W3DModuleFactory *modFactory = NEW W3DModuleFactory;
	CHECK(modFactory != NULL, "W3DModuleFactory allocated");
	modFactory->init();
	CHECK(modFactory->findModuleInterfaceMask(AsciiString("W3DModelDraw"), MODULETYPE_DRAW) != 0,
	      "W3DModelDraw registered in W3DModuleFactory");
	CHECK(modFactory->findModuleInterfaceMask(AsciiString("W3DTankDraw"), MODULETYPE_DRAW) != 0,
	      "W3DTankDraw registered in W3DModuleFactory");
	CHECK(modFactory->findModuleInterfaceMask(AsciiString("W3DLaserDraw"), MODULETYPE_DRAW) != 0,
	      "W3DLaserDraw registered in W3DModuleFactory");
#if CNC_TEST_BASE_GENERALS
	CHECK(modFactory->findModuleInterfaceMask(AsciiString("W3DDependencyModelDraw"), MODULETYPE_DRAW) != 0,
	      "W3DDependencyModelDraw registered in W3DModuleFactory");
#else
	CHECK(modFactory->findModuleInterfaceMask(AsciiString("W3DTreeDraw"), MODULETYPE_DRAW) != 0,
	      "W3DTreeDraw registered in W3DModuleFactory");
#endif
	delete modFactory;
	std::printf("  [OK] W3DModuleFactory registered W3D draw modules\n");

	// 3. W3DThingFactory
	W3DThingFactory *thingFactory = NEW W3DThingFactory;
	CHECK(thingFactory != NULL, "W3DThingFactory allocated");
	thingFactory->init();
	delete thingFactory;
	std::printf("  [OK] W3DThingFactory init/destroy\n");

	// 4. W3DFunctionLexicon resolves W3D UI draw & layout init callbacks
	W3DFunctionLexicon *lexicon = NEW W3DFunctionLexicon;
	CHECK(lexicon != NULL, "W3DFunctionLexicon allocated");
	lexicon->init();
	const NameKeyType btnDrawKey = TheNameKeyGenerator->nameToKey("W3DGadgetPushButtonDraw");
	const NameKeyType menuInitKey = TheNameKeyGenerator->nameToKey("W3DMainMenuInit");
	CHECK(lexicon->gameWinDrawFunc(btnDrawKey) != NULL,
	      "W3DFunctionLexicon resolved W3DGadgetPushButtonDraw");
	CHECK(lexicon->winLayoutInitFunc(menuInitKey) != NULL,
	      "W3DFunctionLexicon resolved W3DMainMenuInit");
	delete lexicon;
	std::printf("  [OK] W3DFunctionLexicon resolved W3D UI callbacks\n");

	// 5. W3DDisplay mode enumeration (headless WW3D device)
	WWMath::Init();
	WW3DErrorType err = WW3D::Init(NULL);
	CHECK(err == WW3D_ERROR_OK, "WW3D::Init(NULL) succeeded");

	W3DDisplay *display = NEW W3DDisplay;
	CHECK(display != NULL, "W3DDisplay allocated");
	const Int modeCount = display->getDisplayModeCount();
	CHECK(modeCount > 0, "W3DDisplay::getDisplayModeCount() > 0");

	Int xres = 0, yres = 0, bitDepth = 0;
	display->getDisplayModeDescription(0, &xres, &yres, &bitDepth);
	CHECK(xres >= 800 && yres >= 600 && bitDepth >= 24,
	      "W3DDisplay::getDisplayModeDescription(0) returned valid mode");
	std::printf("  [OK] W3DDisplay enumerated %d modes (mode 0: %dx%dx%d)\n",
	            modeCount, xres, yres, bitDepth);

	// ~W3DDisplay shuts down WW3D & WWMath cleanly
	delete display;
	display = NULL;

	delete TheNameKeyGenerator;
	TheNameKeyGenerator = NULL;

	shutdownMemoryManager();

	std::printf("=== W3DDevice Integration Test PASSED ===\n");
	return 0;
}
