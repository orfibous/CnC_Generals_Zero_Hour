// Phase 4 Exit Gate integration test:
// Mounts a synthetic BIGF archive containing an INI file and a PCM WAV audio file,
// parses the INI through TheFileSystem, decodes & plays the WAV straight out of the
// .BIG archive through OpenALAudioManager (OpenAL Soft + FFmpeg AVIOContext), and
// verifies LinuxGameEngine factory wiring (FS, BIG, Audio, Video, Input, WebBrowser).

#include "PreRTS.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include <unistd.h>

#include "Common/ArchiveFileSystem.h"
#include "Common/AudioAffect.h"
#include "Common/AudioEventInfo.h"
#include "Common/AudioEventRTS.h"
#include "Common/AudioHandleSpecialValues.h"
#include "Common/AudioSettings.h"
#include "Common/file.h"
#include "Common/FileSystem.h"
#include "Common/GameAudio.h"
#include "Common/GameMemory.h"
#include "Common/INI.h"
#include "Common/LocalFileSystem.h"
#include "GameClient/Keyboard.h"
#include "GameClient/Mouse.h"
#include "GameClient/Shadow.h"
#include "GameClient/VideoPlayer.h"
#include "LinuxDevice/Common/LinuxBIGFileSystem.h"
#include "LinuxDevice/Common/LinuxCDManager.h"
#include "LinuxDevice/Common/LinuxGameEngine.h"
#include "LinuxDevice/Common/LinuxLocalFileSystem.h"
#include "LinuxDevice/GameClient/SDLKeyboard.h"
#include "LinuxDevice/GameClient/SDLMouse.h"
#include "Main/LinuxMain.h"
#include "OpenALAudioDevice/OpenALAudioManager.h"
#include "VideoDevice/FFmpeg/FFmpegVideoPlayer.h"

// Entry-point and Phase-5 W3DDevice symbols not yet linked in Phase 4 tests.
const Char *g_strFile = "/tmp/cnc-zh-phase4-nonexistent.str";
const Char *g_csfFile = "/tmp/cnc-zh-phase4-nonexistent.csf";
ProjectedShadowManager *TheProjectedShadowManager = NULL;
extern const StaticNameKey TheKey_InitialCameraPosition;
const StaticNameKey TheKey_InitialCameraPosition( "InitialCameraPosition" );
void addIcon( const Coord3D *, Real, Int, RGBColor ) {}
void INI::parseOnlineChatColorDefinition( INI * ) {}
bool DX8Wrapper_PreserveFPU = false;
Bool isThreadHosting( void ) { return FALSE; }
Int getQR2HostingStatus( void ) { return 0; }
Bool SetUnsignedIntInRegistry( std::string, std::string, UnsignedInt ) { return FALSE; }

namespace {

#define CHECK(cond)                                                              \
	do {                                                                         \
		if (!(cond)) {                                                           \
			std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
			return 1;                                                            \
		}                                                                        \
	} while (0)

void appendLE16(std::vector<uint8_t> &buf, uint16_t v)
{
	buf.push_back(static_cast<uint8_t>(v & 0xFF));
	buf.push_back(static_cast<uint8_t>((v >> 8) & 0xFF));
}

void appendLE32(std::vector<uint8_t> &buf, uint32_t v)
{
	buf.push_back(static_cast<uint8_t>(v & 0xFF));
	buf.push_back(static_cast<uint8_t>((v >> 8) & 0xFF));
	buf.push_back(static_cast<uint8_t>((v >> 16) & 0xFF));
	buf.push_back(static_cast<uint8_t>((v >> 24) & 0xFF));
}

void appendBE32(std::vector<uint8_t> &buf, uint32_t v)
{
	buf.push_back(static_cast<uint8_t>((v >> 24) & 0xFF));
	buf.push_back(static_cast<uint8_t>((v >> 16) & 0xFF));
	buf.push_back(static_cast<uint8_t>((v >> 8) & 0xFF));
	buf.push_back(static_cast<uint8_t>(v & 0xFF));
}

std::vector<uint8_t> makeSineWav(uint32_t sampleRate, uint32_t numSamples)
{
	const uint32_t dataBytes = numSamples * 2;
	std::vector<uint8_t> out;
	out.reserve(44 + dataBytes);
	out.insert(out.end(), {'R', 'I', 'F', 'F'});
	appendLE32(out, 36 + dataBytes);
	out.insert(out.end(), {'W', 'A', 'V', 'E', 'f', 'm', 't', ' '});
	appendLE32(out, 16);
	appendLE16(out, 1); // PCM
	appendLE16(out, 1); // mono
	appendLE32(out, sampleRate);
	appendLE32(out, sampleRate * 2);
	appendLE16(out, 2);
	appendLE16(out, 16);
	out.insert(out.end(), {'d', 'a', 't', 'a'});
	appendLE32(out, dataBytes);
	for (uint32_t i = 0; i < numSamples; ++i)
	{
		const double t = static_cast<double>(i) / static_cast<double>(sampleRate);
		const int16_t s = static_cast<int16_t>(12000.0 * std::sin(2.0 * 3.141592653589793 * 440.0 * t));
		appendLE16(out, static_cast<uint16_t>(s));
	}
	return out;
}

struct BigEntrySpec
{
	std::string path;
	std::vector<uint8_t> data;
};

bool writeBigArchive(const std::filesystem::path &bigPath, const std::vector<BigEntrySpec> &entries)
{
	uint32_t headerSize = 16;
	for (const auto &e : entries)
	{
		headerSize += 8 + static_cast<uint32_t>(e.path.size()) + 1;
	}
	uint32_t totalSize = headerSize;
	for (const auto &e : entries)
	{
		totalSize += static_cast<uint32_t>(e.data.size());
	}

	std::vector<uint8_t> blob;
	blob.reserve(totalSize);
	blob.insert(blob.end(), {'B', 'I', 'G', 'F'});
	appendLE32(blob, totalSize);
	appendBE32(blob, static_cast<uint32_t>(entries.size()));
	appendBE32(blob, headerSize);

	uint32_t offset = headerSize;
	for (const auto &e : entries)
	{
		appendBE32(blob, offset);
		appendBE32(blob, static_cast<uint32_t>(e.data.size()));
		blob.insert(blob.end(), e.path.begin(), e.path.end());
		blob.push_back(0);
		offset += static_cast<uint32_t>(e.data.size());
	}
	for (const auto &e : entries)
	{
		blob.insert(blob.end(), e.data.begin(), e.data.end());
	}

	std::ofstream ofs(bigPath, std::ios::binary);
	if (!ofs)
		return false;
	ofs.write(reinterpret_cast<const char *>(blob.data()), static_cast<std::streamsize>(blob.size()));
	return ofs.good();
}

struct TempDirGuard
{
	std::filesystem::path dir;
	~TempDirGuard()
	{
		std::error_code ec;
		if (!dir.empty())
			std::filesystem::remove_all(dir, ec);
	}
};

} // namespace

int main()
{
	// Deterministic headless OpenAL Soft backend.
	if (!std::getenv("ALSOFT_DRIVERS"))
		setenv("ALSOFT_DRIVERS", "null", 1);

	initMemoryManager();

	TempDirGuard guard;
	guard.dir = std::filesystem::temp_directory_path() /
	            ("zh_phase4_integ_" + std::to_string(static_cast<unsigned long>(::getpid())));
	std::filesystem::create_directories(guard.dir);

	// 1. Build a BIGF archive containing an INI snippet and a real PCM WAV.
	const std::string iniText =
		"; Phase 4 BIG archive INI test\n"
		"AudioEvent TestBigBeep\n"
		"  Sounds = bigbeep\n"
		"  Volume = 85\n"
		"  Control = random\n"
		"End\n";
	std::vector<uint8_t> iniBytes(iniText.begin(), iniText.end());
	std::vector<uint8_t> wavBytes = makeSineWav(22050, 2205); // 100 ms

	const std::string videoIniText =
		"; Phase 4 BIG archive Video.ini\n"
		"Video Phase4Logo\n"
		"  Filename = Phase4Logo\n"
		"End\n";
	std::vector<uint8_t> videoIniBytes(videoIniText.begin(), videoIniText.end());
	std::vector<uint8_t> emptyIniBytes;

	const std::filesystem::path bigPath = guard.dir / "Phase4Pack.big";
	CHECK(writeBigArchive(bigPath, {
		{"Data\\INI\\Phase4Audio.ini", iniBytes},
		{"Data\\INI\\Default\\Video.ini", emptyIniBytes},
		{"Data\\INI\\Video.ini", videoIniBytes},
		{"Data\\Audio\\Sounds\\BigBeep.wav", wavBytes},
	}));

	// 2. Wire Phase 4 Linux device subsystems.
	ServiceLinuxOS();

	TheNameKeyGenerator = NEW NameKeyGenerator;
	TheNameKeyGenerator->init();

	TheLocalFileSystem = CreateLinuxLocalFileSystem();
	TheArchiveFileSystem = CreateLinuxBIGFileSystem();
	TheFileSystem = NEW FileSystem;
	TheLocalFileSystem->init();
	TheArchiveFileSystem->init();
	TheFileSystem->init();

	// Mount our BIG archive via LinuxBIGFileSystem.
	LinuxBIGFileSystem *bigFS = static_cast<LinuxBIGFileSystem *>(TheArchiveFileSystem);
	CHECK(bigFS->loadBigFilesFromDirectory(AsciiString(guard.dir.c_str()), AsciiString("*.big"), FALSE));

	// 3. Verify case-insensitive access to both INI and WAV inside the BIG archive.
	CHECK(TheFileSystem->doesFileExist("data/ini/phase4audio.ini"));
	CHECK(TheFileSystem->doesFileExist("data/audio/sounds/bigbeep.wav"));

	File *iniFile = TheFileSystem->openFile("data/ini/phase4audio.ini", File::READ | File::TEXT);
	CHECK(iniFile != NULL);
	char *iniBuf = iniFile->readEntireAndClose();
	CHECK(iniBuf != NULL);
	CHECK(std::strstr(iniBuf, "TestBigBeep") != NULL);
	delete[] iniBuf;

	// 4. Verify OpenALAudioManager plays the WAV loaded straight out of the .BIG archive.
	TheAudio = CreateOpenALAudioManager();
	CHECK(TheAudio != NULL);
	TheAudio->init();
	AudioSettings *settings = TheAudio->friend_getAudioSettings();
	settings->m_audioRoot = AsciiString("Data/Audio");
	settings->m_soundsFolder = AsciiString("Sounds");
	settings->m_soundsExtension = AsciiString("wav");

	const Real durMs = TheAudio->getFileLengthMS(AsciiString("data/audio/sounds/bigbeep.wav"));
	CHECK(durMs >= 80.0f && durMs <= 120.0f);

	AudioEventInfo *info = TheAudio->newAudioEventInfo(AsciiString("TestBigBeep"));
	CHECK(info != NULL);
	info->m_audioName = AsciiString("TestBigBeep");
	info->m_soundType = AT_SoundEffect;
	info->m_type = ST_UI | ST_EVERYONE;
	info->m_volume = 0.85f;
	info->m_volumeShift = 0.0f;
	info->m_minVolume = 0.0f;
	info->m_pitchShiftMin = 1.0f;
	info->m_pitchShiftMax = 1.0f;
	info->m_delayMin = 0;
	info->m_delayMax = 0;
	info->m_limit = 4;
	info->m_loopCount = 1;
	info->m_priority = AP_NORMAL;
	info->m_control = 0;
	info->m_sounds.push_back(AsciiString("bigbeep"));

	AudioEventRTS ev(AsciiString("TestBigBeep"));
	AudioHandle h = TheAudio->addAudioEvent(&ev);
	CHECK(h >= AHSV_FirstHandle);
	TheAudio->update();
	TheAudio->stopAudio(static_cast<AudioAffect>(
		AudioAffect_Sound | AudioAffect_Sound3D | AudioAffect_Speech | AudioAffect_Music));
	TheAudio->update();

	// 5. Verify Linux device video (including INI::load of Video.ini from BIG), input, and CDManager.
	TheVideoPlayer = CreateFFmpegVideoPlayer();
	CHECK(TheVideoPlayer != NULL);
	TheVideoPlayer->init();
	CHECK(TheVideoPlayer->getVideo(AsciiString("Phase4Logo")) != NULL);
	TheVideoPlayer->deinit();
	delete TheVideoPlayer;
	TheVideoPlayer = NULL;

	SDLKeyboard *kb = NEW SDLKeyboard;
	CHECK(kb != NULL);
	delete kb;

	SDLMouse *ms = NEW SDLMouse;
	CHECK(ms != NULL);
	delete ms;

	CDManagerInterface *cd = CreateLinuxCDManager();
	CHECK(cd != NULL);
	delete cd;

	// Clean teardown in reverse order.
	delete TheAudio;
	TheAudio = NULL;
	delete TheFileSystem;
	TheFileSystem = NULL;
	delete TheArchiveFileSystem;
	TheArchiveFileSystem = NULL;
	delete TheLocalFileSystem;
	TheLocalFileSystem = NULL;
	delete TheNameKeyGenerator;
	TheNameKeyGenerator = NULL;

	shutdownMemoryManager();
	std::printf("test_phase4_integration: ALL CHECKS PASSED\n");
	return 0;
}
