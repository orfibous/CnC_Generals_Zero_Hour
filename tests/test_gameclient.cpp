// Standalone GameClient tests: .csf UTF-16LE decoding, .str CRLF loading, IMEManager, KeyDefs, Color.
#include "PreRTS.h"
#include "Common/FileSystem.h"
#include "Common/LocalFile.h"
#include "Common/LocalFileSystem.h"
#include "Common/UnicodeWire.h"
#include "GameClient/Color.h"
#include "GameClient/GameText.h"
#include "GameClient/IMEManager.h"
#include "GameClient/KeyDefs.h"

#include <cstdlib>
#define TEST_ASSERT(expr) do { \
    if (!(expr)) { \
        std::fprintf(stderr, "TEST_ASSERT failed at %s:%d: %s\n", __FILE__, __LINE__, #expr); \
        std::abort(); \
    } \
} while (false)
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

// Globals normally defined in Main/WinMain.cpp
const Char *g_strFile = "/tmp/cnc-zh-nonexistent-string-file.str";
const Char *g_csfFile = "/tmp/cnc-zh-nonexistent-csf-file.csf";

// Bounded memory pools for standalone test executable
void userMemoryManagerGetDmaParms(Int *count, const PoolInitRec **parms) {
    static const PoolInitRec pools[] = {
        {"test16", 16, 64, 32},
        {"test64", 64, 64, 32},
        {"test256", 256, 64, 32},
        {"test1024", 1024, 64, 32}
    };
    *count = 4;
    *parms = pools;
}
void userMemoryManagerInitPools() {}
void userMemoryAdjustPoolSize(const char *, Int &initial, Int &overflow) {
    if (initial <= 0) initial = 16;
    if (overflow <= 0) overflow = 16;
}

class TestLocalFile : public LocalFile {
    MEMORY_POOL_GLUE_WITH_EXPLICIT_CREATE(TestLocalFile, "TestLocalFile", 8, 8)
};
TestLocalFile::~TestLocalFile() = default;

class TestLocalFileSystem : public LocalFileSystem {
public:
    void init() override {}
    void reset() override {}
    void update() override {}
    File *openFile(const Char *filename, Int access) override {
        TestLocalFile *file = newInstance(TestLocalFile);
        if (!file->open(filename, access)) {
            file->deleteInstance();
            return NULL;
        }
        file->deleteOnClose();
        return file;
    }
    Bool doesFileExist(const Char *filename) const override {
        return filename && access(filename, F_OK) == 0 ? TRUE : FALSE;
    }
    void getFileListInDirectory(const AsciiString &, const AsciiString &, const AsciiString &,
                                FilenameList &, Bool) const override {}
    Bool getFileInfo(const AsciiString &, FileInfo *) const override { return FALSE; }
    Bool createDirectory(AsciiString) override { return FALSE; }
};

namespace {

constexpr Int kCsfId             = ('C' << 24) | ('S' << 16) | ('F' << 8) | (' ');
constexpr Int kCsfLabel          = ('L' << 24) | ('B' << 16) | ('L' << 8) | (' ');
constexpr Int kCsfString         = ('S' << 24) | ('T' << 16) | ('R' << 8) | (' ');
constexpr Int kCsfStringWithWave = ('S' << 24) | ('T' << 16) | ('R' << 8) | ('W');

struct CsfEntry {
    const char *label;
    const wchar_t *text;
    const char *wave; // optional
};

void writeInt32(FILE *fp, Int v) {
    TEST_ASSERT(fwrite(&v, sizeof(Int), 1, fp) == 1);
}

void writeSyntheticCsf(const char *path, const std::vector<CsfEntry> &entries) {
    FILE *fp = fopen(path, "wb");
    TEST_ASSERT(fp != NULL);

    // Header: id, version, num_labels, num_strings, skip, langid
    writeInt32(fp, kCsfId);
    writeInt32(fp, 3);
    writeInt32(fp, static_cast<Int>(entries.size()));
    writeInt32(fp, static_cast<Int>(entries.size()));
    writeInt32(fp, 0);
    writeInt32(fp, 0);

    for (const CsfEntry &entry : entries) {
        writeInt32(fp, kCsfLabel);
        writeInt32(fp, 1); // 1 string per label
        Int labelLen = static_cast<Int>(strlen(entry.label));
        writeInt32(fp, labelLen);
        TEST_ASSERT(fwrite(entry.label, 1, static_cast<size_t>(labelLen), fp) == static_cast<size_t>(labelLen));

        const bool hasWave = (entry.wave != NULL && entry.wave[0] != '\0');
        writeInt32(fp, hasWave ? kCsfStringWithWave : kCsfString);

        // Encode native wchar_t to UTF-16LE bytes, then bitwise-invert each 16-bit unit per CSF format
        std::vector<uint8_t> utf16le = UnicodeWire::encode(entry.text);
        TEST_ASSERT((utf16le.size() % 2) == 0);
        const Int numUnits = static_cast<Int>(utf16le.size() / 2);
        writeInt32(fp, numUnits);

        std::vector<UnsignedShort> invertedUnits(static_cast<size_t>(numUnits));
        for (Int i = 0; i < numUnits; ++i) {
            UnsignedShort unit = static_cast<UnsignedShort>(
                static_cast<UnsignedShort>(utf16le[static_cast<size_t>(i) * 2]) |
                (static_cast<UnsignedShort>(utf16le[static_cast<size_t>(i) * 2 + 1]) << 8));
            invertedUnits[static_cast<size_t>(i)] = static_cast<UnsignedShort>(~unit);
        }
        if (numUnits > 0) {
            TEST_ASSERT(fwrite(invertedUnits.data(), sizeof(UnsignedShort),
                          static_cast<size_t>(numUnits), fp) == static_cast<size_t>(numUnits));
        }

        if (hasWave) {
            Int waveLen = static_cast<Int>(strlen(entry.wave));
            writeInt32(fp, waveLen);
            TEST_ASSERT(fwrite(entry.wave, 1, static_cast<size_t>(waveLen), fp) == static_cast<size_t>(waveLen));
        }
    }

    fclose(fp);
}

void testGameTextCsfAndStr() {
    char csfPath[] = "/tmp/zh-test-gameclient-XXXXXX";
    int fd = mkstemp(csfPath);
    TEST_ASSERT(fd >= 0);
    close(fd);

    char mapStrPath[] = "/tmp/zh-test-mapstr-XXXXXX";
    int fd2 = mkstemp(mapStrPath);
    TEST_ASSERT(fd2 >= 0);
    close(fd2);

    const std::vector<CsfEntry> entries = {
        {"GUI:AsciiTitle", L"Command & Conquer: Generals", NULL},
        {"GUI:FrenchAccent", L"\u00C9quipe sp\u00E9ciale \u2014 r\u00E9sum\u00E9 na\u00EFve", NULL},
        {"GUI:GreekCyrillic", L"\u0395\u03BB\u03BB\u03AC\u03B4\u03B1 / \u0413\u0435\u043D\u0435\u0440\u0430\u043B\u044B \u03A9\u03A8", NULL},
        {"GUI:SurrogateEmoji", L"Zero Hour \U0001F680 Launch", "rocket01"},
        {"GUI:Command&ConquerGenerals", L"Generals Zero Hour", NULL},
    };
    writeSyntheticCsf(csfPath, entries);

    // Also write a synthetic CRLF .str file for initMapStringFile verification
    {
        FILE *sfp = fopen(mapStrPath, "wb");
        TEST_ASSERT(sfp != NULL);
        const char *strContent =
            "// Comment line\r\n"
            "MAP:Briefing\r\n"
            "\"Hold the ridge\\nReinforcements incoming.\"\r\n"
            "END\r\n";
        TEST_ASSERT(fwrite(strContent, 1, strlen(strContent), sfp) == strlen(strContent));
        fclose(sfp);
    }

    TestLocalFileSystem localFS;
    FileSystem fs;
    TheLocalFileSystem = &localFS;
    TheFileSystem = &fs;

    g_csfFile = csfPath;
    TheGameText = CreateGameTextInterface();
    TEST_ASSERT(TheGameText != NULL);
    TheGameText->init();

    // Verify exact byte-for-byte Unicode decoding of every CSF entry
    for (const CsfEntry &entry : entries) {
        Bool exists = FALSE;
        UnicodeString actual = TheGameText->fetch(entry.label, &exists);
        TEST_ASSERT(exists == TRUE);
        TEST_ASSERT(actual == UnicodeString(entry.text));
    }

    // Verify case-insensitive label lookup
    {
        Bool exists = FALSE;
        UnicodeString actual = TheGameText->fetch("gui:frenchaccent", &exists);
        TEST_ASSERT(exists == TRUE);
        TEST_ASSERT(actual == UnicodeString(entries[1].text));
    }

    // Verify missing string formatting on Linux (%S narrow arg)
    {
        Bool exists = TRUE;
        UnicodeString missing = TheGameText->fetch("GUI:DoesNotExist", &exists);
        TEST_ASSERT(exists == FALSE);
        TEST_ASSERT(missing == UnicodeString(L"MISSING: 'GUI:DoesNotExist'"));
    }

    // Verify prefix search
    {
        AsciiStringVec matches = TheGameText->getStringsWithLabelPrefix(AsciiString("GUI:"));
        TEST_ASSERT(matches.size() == entries.size());
    }

    // Verify CRLF .str map string file loading
    {
        TheGameText->initMapStringFile(AsciiString(mapStrPath));
        Bool exists = FALSE;
        UnicodeString mapLine = TheGameText->fetch("MAP:Briefing", &exists);
        TEST_ASSERT(exists == TRUE);
        TEST_ASSERT(mapLine == UnicodeString(L"Hold the ridge\nReinforcements incoming."));
        TheGameText->reset();
    }

    delete TheGameText;
    TheGameText = NULL;

    TheFileSystem = NULL;
    TheLocalFileSystem = NULL;

    unlink(csfPath);
    unlink(mapStrPath);
}

void testIMEManager() {
    TheIMEManager = CreateIMEManagerInterface();
    TEST_ASSERT(TheIMEManager != NULL);

    TheIMEManager->init();
    TEST_ASSERT(TheIMEManager->isEnabled() == TRUE);
    TEST_ASSERT(TheIMEManager->isComposing() == FALSE);
    TEST_ASSERT(TheIMEManager->getWindow() == NULL);
    TEST_ASSERT(TheIMEManager->getCandidateCount() == 0);
    TEST_ASSERT(TheIMEManager->getCompositionCursorPosition() == 0);
    TEST_ASSERT(TheIMEManager->getIndexBase() == 1);
    TEST_ASSERT(TheIMEManager->getSelectedCandidateIndex() == 0);
    TEST_ASSERT(TheIMEManager->getCandidatePageSize() == 0);
    TEST_ASSERT(TheIMEManager->getCandidatePageStart() == 0);
    TEST_ASSERT(TheIMEManager->getCandidate(0) == &UnicodeString::TheEmptyString);
    TEST_ASSERT(TheIMEManager->serviceIMEMessage(NULL, 0, 0, 0) == FALSE);
    TEST_ASSERT(TheIMEManager->result() == 0);

    UnicodeString comp(L"stale");
    TheIMEManager->getCompositionString(comp);
    TEST_ASSERT(comp.isEmpty());

    TheIMEManager->disable();
    TEST_ASSERT(TheIMEManager->isEnabled() == FALSE);
    TheIMEManager->enable();
    TEST_ASSERT(TheIMEManager->isEnabled() == TRUE);

    TheIMEManager->reset();
    TheIMEManager->update();
    TheIMEManager->detatch();

    delete TheIMEManager;
    TheIMEManager = NULL;
}

void testKeyDefsAndColors() {
    static_assert(KEY_ESC == 0x01, "KEY_ESC must match DIK_ESCAPE");
    static_assert(KEY_ENTER == 0x1C, "KEY_ENTER must match DIK_RETURN");
    static_assert(KEY_A == 0x1E, "KEY_A must match DIK_A");
    static_assert(KEY_SPACE == 0x39, "KEY_SPACE must match DIK_SPACE");
    static_assert(KEY_F1 == 0x3B, "KEY_F1 must match DIK_F1");
    static_assert(KEY_F12 == 0x58, "KEY_F12 must match DIK_F12");
    static_assert(KEY_UP == 0xC8, "KEY_UP must match DIK_UPARROW");
    static_assert(KEY_NONE == 0x00, "KEY_NONE must be 0x00");
    static_assert(KEY_LOST == 0xFF, "KEY_LOST must be 0xFF");

    const Color c = GameMakeColor(0x12, 0x34, 0x56, 0x78);
    UnsignedByte r = 0, g = 0, b = 0, a = 0;
    GameGetColorComponents(c, &r, &g, &b, &a);
    TEST_ASSERT(r == 0x12);
    TEST_ASSERT(g == 0x34);
    TEST_ASSERT(b == 0x56);
    TEST_ASSERT(a == 0x78);

    Real rf = 0.0f, gf = 0.0f, bf = 0.0f, af = 0.0f;
    GameGetColorComponentsReal(c, &rf, &gf, &bf, &af);
    TEST_ASSERT(std::fabs(rf - (0x12 / 255.0f)) < 1e-4f);
    TEST_ASSERT(std::fabs(gf - (0x34 / 255.0f)) < 1e-4f);
    TEST_ASSERT(std::fabs(bf - (0x56 / 255.0f)) < 1e-4f);
    TEST_ASSERT(std::fabs(af - (0x78 / 255.0f)) < 1e-4f);

    const Color darkened = GameDarkenColor(GameMakeColor(200, 100, 50, 255), 50);
    GameGetColorComponents(darkened, &r, &g, &b, &a);
    TEST_ASSERT(r < 200 && g < 100 && b < 50);
    TEST_ASSERT(a == 255);
}

} // namespace

int main() {
    initMemoryManager();
    testGameTextCsfAndStr();
    testIMEManager();
    testKeyDefsAndColors();
    shutdownMemoryManager();
    return 0;
}
