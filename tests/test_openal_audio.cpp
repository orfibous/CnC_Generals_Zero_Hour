// Standalone unit tests for OpenALAudioDevice (FFmpeg AVIOContext decoder + OpenAL Soft AudioManager).
#include "PreRTS.h"

#include "OpenALAudioDevice/OpenALAudioDecoder.h"
#include "OpenALAudioDevice/OpenALAudioManager.h"

#include "Common/ArchiveFileSystem.h"
#include "Common/AudioAffect.h"
#include "Common/AudioEventInfo.h"
#include "Common/AudioEventRTS.h"
#include "Common/AudioHandleSpecialValues.h"
#include "Common/AudioSettings.h"
#include "Common/FileSystem.h"
#include "Common/GameAudio.h"
#include "Common/LocalFile.h"
#include "Common/LocalFileSystem.h"
#include "Common/NameKeyGenerator.h"
#include "Common/OSDisplay.h"

#include "GameClient/MapUtil.h"
#include "GameClient/VideoPlayer.h"
#include "GameClient/View.h"

#include "GameLogic/TerrainLogic.h"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

// Memory manager test hooks (bounded pools, matching test_common.cpp)
void userMemoryManagerGetDmaParms(Int *count, const PoolInitRec **parms)
{
	static const PoolInitRec pools[] = {
		{ "test16", 16, 64, 32 },
		{ "test64", 64, 64, 32 },
		{ "test256", 256, 64, 32 },
		{ "test1024", 1024, 32, 16 }
	};
	*count = 4;
	*parms = pools;
}
void userMemoryManagerInitPools() {}
void userMemoryAdjustPoolSize(const char *, Int &initial, Int &overflow)
{
	if (initial <= 0)
	{
		initial = 16;
	}
	if (overflow <= 0)
	{
		overflow = 16;
	}
}

// Minimal stubs for GameClient / GameLogic / Device symbols referenced by GameEngine Common audio code.
class GameLogic;
class GameClient;
class ControlBar;
class Team;
class Player
{
public:
	Bool isPlayerActive() const;
	Relationship getRelationship(const Team *) const;
};
class PlayerList
{
public:
	Player *getNthPlayer(Int);
};
class Object
{
public:
	Player *getControllingPlayer() const;
};
class PartitionManager
{
public:
	CellShroudStatus getShroudStatusForPlayer(Int, const Coord3D *) const;
};

View *TheTacticalView = nullptr;
TerrainLogic *TheTerrainLogic = nullptr;
GameLogic *TheGameLogic = nullptr;
GameClient *TheGameClient = nullptr;
ControlBar *TheControlBar = nullptr;
PartitionManager *ThePartitionManager = nullptr;
VideoPlayerInterface *TheVideoPlayer = nullptr;
MapCache *TheMapCache = nullptr;
GlobalData *TheWritableGlobalData = nullptr;
SubsystemInterfaceList *TheSubsystemList = nullptr;
PlayerList *ThePlayerList = nullptr;
UpgradeCenter *TheUpgradeCenter = nullptr;

AsciiString MapCache::getMapDir() const { return AsciiString::TheEmptyString; }
AsciiString MapCache::getUserMapDir() const { return AsciiString::TheEmptyString; }
OSDisplayButtonType OSDisplayWarningBox(AsciiString, AsciiString, UnsignedInt, UnsignedInt) { return OSDBT_CANCEL; }
CellShroudStatus PartitionManager::getShroudStatusForPlayer(Int, const Coord3D *) const { return CELLSHROUD_CLEAR; }
Player *Object::getControllingPlayer() const { return nullptr; }
const UpgradeTemplate *UpgradeCenter::findUpgrade(const AsciiString &) const { return nullptr; }
Player *PlayerList::getNthPlayer(Int) { return nullptr; }
Bool Player::isPlayerActive() const { return FALSE; }
Relationship Player::getRelationship(const Team *) const { return NEUTRAL; }

// Minimal INI stubs so standalone audio test links against zh_gameengine_common without pulling in INI::theTypeTable.
INI::INI() {}
INI::~INI() {}
void INI::load(AsciiString, INILoadType, Xfer *) {}
void INI::loadDirectory(AsciiString, Bool, INILoadType, Xfer *) {}
void INI::initFromINI(void *, const FieldParse *) {}
void INI::parseInt(INI *, void *, void *, const void *) {}
void INI::parseUnsignedInt(INI *, void *, void *, const void *) {}
void INI::parseReal(INI *, void *, void *, const void *) {}
void INI::parseBool(INI *, void *, void *, const void *) {}
void INI::parseAsciiString(INI *, void *, void *, const void *) {}
void INI::parsePercentToReal(INI *, void *, void *, const void *) {}
void INI::parseBitString32(INI *, void *, void *, const void *) {}
void INI::parseIndexList(INI *, void *, void *, const void *) {}
void INI::parseDurationUnsignedInt(INI *, void *, void *, const void *) {}
void INI::parseSoundsList(INI *, void *, void *, const void *) {}
void INI::parseAudioEventRTS(INI *, void *, void *, const void *) {}
const char *INI::getNextToken(const char *) { return ""; }
Int INI::scanInt(const char *) { return 0; }
Real INI::scanReal(const char *) { return 0.0f; }

namespace
{

class TestLocalFile : public LocalFile
{
	MEMORY_POOL_GLUE_WITH_EXPLICIT_CREATE(TestLocalFile, "TestLocalFile", 16, 16)
};
TestLocalFile::~TestLocalFile() = default;

class TestLocalFileSystem : public LocalFileSystem
{
public:
	void init() override {}
	void reset() override {}
	void update() override {}

	File *openFile(const Char *filename, Int access) override
	{
		if (!filename || *filename == '\0')
		{
			return nullptr;
		}
		auto *file = newInstance(TestLocalFile);
		if (!file->open(filename, access == 0 ? (File::READ | File::BINARY) : access))
		{
			file->deleteInstance();
			return nullptr;
		}
		file->deleteOnClose();
		return file;
	}

	Bool doesFileExist(const Char *filename) const override
	{
		if (!filename || *filename == '\0')
		{
			return FALSE;
		}
		std::string native(filename);
		std::replace(native.begin(), native.end(), '\\', '/');
		return std::filesystem::exists(native) ? TRUE : FALSE;
	}

	void getFileListInDirectory(const AsciiString &, const AsciiString &, const AsciiString &, FilenameList &, Bool) const override {}
	Bool getFileInfo(const AsciiString &, FileInfo *) const override { return FALSE; }
	Bool createDirectory(AsciiString) override { return FALSE; }
};

class TestArchiveFileSystem : public ArchiveFileSystem
{
public:
	void init(void) override {}
	void update(void) override {}
	void reset(void) override {}
	void postProcessLoad(void) override {}
	ArchiveFile *openArchiveFile(const Char *) override { return nullptr; }
	void closeArchiveFile(const Char *) override {}
	void closeAllArchiveFiles(void) override {}
	void closeAllFiles(void) override {}
	Bool loadBigFilesFromDirectory(AsciiString, AsciiString, Bool) override { return FALSE; }
};

struct TempDirGuard
{
	std::filesystem::path dir;

	TempDirGuard()
	{
		char tmpl[] = "/tmp/zh-openal-audio-XXXXXX";
		char *created = mkdtemp(tmpl);
		assert(created != nullptr);
		dir = created;
	}

	~TempDirGuard()
	{
		std::error_code ec;
		std::filesystem::remove_all(dir, ec);
	}
};

void appendU16LE(std::vector<UnsignedByte> &out, uint16_t v)
{
	out.push_back(static_cast<UnsignedByte>(v & 0xFF));
	out.push_back(static_cast<UnsignedByte>((v >> 8) & 0xFF));
}

void appendU32LE(std::vector<UnsignedByte> &out, uint32_t v)
{
	out.push_back(static_cast<UnsignedByte>(v & 0xFF));
	out.push_back(static_cast<UnsignedByte>((v >> 8) & 0xFF));
	out.push_back(static_cast<UnsignedByte>((v >> 16) & 0xFF));
	out.push_back(static_cast<UnsignedByte>((v >> 24) & 0xFF));
}

struct GeneratedWav
{
	std::vector<UnsignedByte> wavBytes;
	std::vector<int16_t> pcmSamples;
	Int sampleRate = 0;
	Int channels = 0;
	Real durationMS = 0.0f;
};

GeneratedWav generateSineWav(Int sampleRate, Int channels, Int durationMS, Real freqHz)
{
	GeneratedWav result;
	result.sampleRate = sampleRate;
	result.channels = channels;

	const Int frameCount = (sampleRate * durationMS) / 1000;
	result.durationMS = static_cast<Real>((static_cast<double>(frameCount) * 1000.0) / static_cast<double>(sampleRate));
	result.pcmSamples.resize(static_cast<size_t>(frameCount) * static_cast<size_t>(channels));

	const double twoPi = 6.28318530717958647692;
	for (Int f = 0; f < frameCount; ++f)
	{
		const double t = static_cast<double>(f) / static_cast<double>(sampleRate);
		const double leftVal = std::sin(twoPi * static_cast<double>(freqHz) * t);
		const int16_t s0 = static_cast<int16_t>(leftVal * 16000.0);
		if (channels == 1)
		{
			result.pcmSamples[static_cast<size_t>(f)] = s0;
		}
		else
		{
			const double rightVal = std::sin(twoPi * static_cast<double>(freqHz * 2.0f) * t);
			const int16_t s1 = static_cast<int16_t>(rightVal * 16000.0);
			result.pcmSamples[static_cast<size_t>(f) * 2] = s0;
			result.pcmSamples[static_cast<size_t>(f) * 2 + 1] = s1;
		}
	}

	const uint32_t dataBytes = static_cast<uint32_t>(result.pcmSamples.size() * sizeof(int16_t));
	const uint16_t bitsPerSample = 16;
	const uint16_t blockAlign = static_cast<uint16_t>(channels * (bitsPerSample / 8));
	const uint32_t byteRate = static_cast<uint32_t>(sampleRate) * blockAlign;
	const uint32_t riffSize = 36u + dataBytes;

	result.wavBytes.reserve(44u + dataBytes);
	const char riff[4] = { 'R', 'I', 'F', 'F' };
	const char wave[4] = { 'W', 'A', 'V', 'E' };
	const char fmt[4] = { 'f', 'm', 't', ' ' };
	const char data[4] = { 'd', 'a', 't', 'a' };

	result.wavBytes.insert(result.wavBytes.end(), riff, riff + 4);
	appendU32LE(result.wavBytes, riffSize);
	result.wavBytes.insert(result.wavBytes.end(), wave, wave + 4);
	result.wavBytes.insert(result.wavBytes.end(), fmt, fmt + 4);
	appendU32LE(result.wavBytes, 16u);
	appendU16LE(result.wavBytes, 1u); // PCM
	appendU16LE(result.wavBytes, static_cast<uint16_t>(channels));
	appendU32LE(result.wavBytes, static_cast<uint32_t>(sampleRate));
	appendU32LE(result.wavBytes, byteRate);
	appendU16LE(result.wavBytes, blockAlign);
	appendU16LE(result.wavBytes, bitsPerSample);
	result.wavBytes.insert(result.wavBytes.end(), data, data + 4);
	appendU32LE(result.wavBytes, dataBytes);

	const auto *pcmRaw = reinterpret_cast<const UnsignedByte *>(result.pcmSamples.data());
	result.wavBytes.insert(result.wavBytes.end(), pcmRaw, pcmRaw + dataBytes);
	return result;
}

void writeFileBytes(const std::filesystem::path &path, const std::vector<UnsignedByte> &bytes)
{
	std::filesystem::create_directories(path.parent_path());
	std::ofstream ofs(path, std::ios::binary);
	assert(ofs.is_open());
	ofs.write(reinterpret_cast<const char *>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
	assert(ofs.good());
}

AudioEventInfo *registerSoundEffect(
	AudioManager *mgr,
	const char *eventName,
	const char *soundStem,
	UnsignedInt typeFlags,
	Real minDist = 50.0f,
	Real maxDist = 500.0f)
{
	AudioEventInfo *info = mgr->newAudioEventInfo(AsciiString(eventName));
	assert(info != nullptr);
	info->m_audioName = AsciiString(eventName);
	info->m_soundType = AT_SoundEffect;
	info->m_volume = 0.8f;
	info->m_volumeShift = 0.0f;
	info->m_minVolume = 0.0f;
	info->m_pitchShiftMin = 1.0f;
	info->m_pitchShiftMax = 1.0f;
	info->m_delayMin = 0;
	info->m_delayMax = 0;
	info->m_limit = 4;
	info->m_loopCount = 1;
	info->m_priority = AP_NORMAL;
	info->m_type = typeFlags;
	info->m_control = 0;
	info->m_lowPassFreq = 0.0f;
	info->m_minDistance = minDist;
	info->m_maxDistance = maxDist;
	info->m_sounds.push_back(AsciiString(soundStem));
	return info;
}

AudioEventInfo *registerStreamEvent(
	AudioManager *mgr,
	const char *eventName,
	const char *filename,
	AudioType soundType)
{
	AudioEventInfo *info = mgr->newAudioEventInfo(AsciiString(eventName));
	assert(info != nullptr);
	info->m_audioName = AsciiString(eventName);
	info->m_filename = AsciiString(filename);
	info->m_soundType = soundType;
	info->m_volume = 0.8f;
	info->m_volumeShift = 0.0f;
	info->m_minVolume = 0.0f;
	info->m_pitchShiftMin = 1.0f;
	info->m_pitchShiftMax = 1.0f;
	info->m_delayMin = 0;
	info->m_delayMax = 0;
	info->m_limit = 0;
	info->m_loopCount = 1;
	info->m_priority = AP_HIGH;
	info->m_type = ST_UI | ST_EVERYONE;
	info->m_control = 0;
	info->m_lowPassFreq = 0.0f;
	info->m_minDistance = 0.0f;
	info->m_maxDistance = 0.0f;
	return info;
}

void testDecoder(const TempDirGuard &tmp, const GeneratedWav &monoWav, const GeneratedWav &stereoWav)
{
	// 1) Decode mono 22050Hz 440Hz WAV from memory
	DecodedAudioData decodedMono;
	assert(OpenALAudioDecoder::decodeFromMemory(monoWav.wavBytes.data(), monoWav.wavBytes.size(), decodedMono, FALSE));
	assert(decodedMono.isValid());
	assert(decodedMono.sampleRate == 22050);
	assert(decodedMono.channels == 1);
	assert(decodedMono.samples.size() == monoWav.pcmSamples.size());
	assert(std::memcmp(decodedMono.samples.data(), monoWav.pcmSamples.data(), monoWav.pcmSamples.size() * sizeof(int16_t)) == 0);
	assert(std::fabs(decodedMono.durationMS - monoWav.durationMS) < 1.0f);

	// 2) Decode stereo 44100Hz WAV from memory (preserving stereo)
	DecodedAudioData decodedStereo;
	assert(OpenALAudioDecoder::decodeFromMemory(stereoWav.wavBytes.data(), stereoWav.wavBytes.size(), decodedStereo, FALSE));
	assert(decodedStereo.isValid());
	assert(decodedStereo.sampleRate == 44100);
	assert(decodedStereo.channels == 2);
	assert(decodedStereo.samples.size() == stereoWav.pcmSamples.size());
	assert(std::memcmp(decodedStereo.samples.data(), stereoWav.pcmSamples.data(), stereoWav.pcmSamples.size() * sizeof(int16_t)) == 0);
	assert(std::fabs(decodedStereo.durationMS - stereoWav.durationMS) < 1.0f);

	// 3) Decode stereo 44100Hz WAV with forceMono=TRUE (for OpenAL 3D spatialization)
	DecodedAudioData decodedDownmix;
	assert(OpenALAudioDecoder::decodeFromMemory(stereoWav.wavBytes.data(), stereoWav.wavBytes.size(), decodedDownmix, TRUE));
	assert(decodedDownmix.isValid());
	assert(decodedDownmix.sampleRate == 44100);
	assert(decodedDownmix.channels == 1);
	assert(decodedDownmix.samples.size() == stereoWav.pcmSamples.size() / 2);
	assert(std::fabs(decodedDownmix.durationMS - stereoWav.durationMS) < 1.0f);

	// 4) Decode from engine File* via custom FFmpeg AVIOContext
	const std::filesystem::path diskPath = tmp.dir / "Sounds" / "mono_tone.wav";
	File *engineFile = TheFileSystem->openFile(diskPath.c_str(), File::READ | File::BINARY);
	assert(engineFile != nullptr);
	DecodedAudioData decodedFile;
	assert(OpenALAudioDecoder::decodeFromFile(engineFile, decodedFile, FALSE));
	engineFile->close();
	assert(decodedFile.sampleRate == 22050);
	assert(decodedFile.channels == 1);
	assert(decodedFile.samples == monoWav.pcmSamples);

	// 5) Probe duration from path
	const Real probedMS = OpenALAudioDecoder::probeDurationMS(AsciiString(diskPath.c_str()));
	assert(std::fabs(probedMS - monoWav.durationMS) < 2.0f);

	// 6) Corrupt data must fail cleanly
	const UnsignedByte garbage[] = { 0x01, 0x02, 0x03, 0x04, 0x05 };
	DecodedAudioData badOut;
	assert(!OpenALAudioDecoder::decodeFromMemory(garbage, sizeof(garbage), badOut, FALSE));
	assert(!badOut.isValid());
}

void exerciseAudioManager(const TempDirGuard &tmp, Bool expectVirtualMode)
{
	AudioManager *baseMgr = CreateOpenALAudioManager();
	assert(baseMgr != nullptr);
	auto *mgr = dynamic_cast<OpenALAudioManager *>(baseMgr);
	assert(mgr != nullptr);

	TheAudio = mgr;
	if (expectVirtualMode)
	{
		mgr->setForceVirtualMode(TRUE);
	}
	mgr->init();

	if (expectVirtualMode)
	{
		assert(mgr->isVirtualMode());
		assert(mgr->getDevice() == nullptr);
	}
	else
	{
		assert(!mgr->isVirtualMode());
		assert(mgr->getDevice() != nullptr);
	}

	assert(mgr->getProviderCount() >= 1);
	assert(mgr->getSelectedProvider() != PROVIDER_ERROR);
	assert(!mgr->getProviderName(0).isEmpty());
	assert(mgr->getNum2DSamples() > 0);
	assert(mgr->getNum3DSamples() > 0);
	assert(mgr->getNumStreams() > 0);

	// Point audio settings to our temp directory layout
	AudioSettings *settings = mgr->friend_getAudioSettings();
	settings->m_audioRoot = AsciiString(tmp.dir.c_str());
	settings->m_soundsFolder = AsciiString("Sounds");
	settings->m_musicFolder = AsciiString("Tracks");
	settings->m_streamingFolder = AsciiString("Speech");
	settings->m_soundsExtension = AsciiString("wav");
	settings->m_fadeAudioFrames = 4;

	registerSoundEffect(mgr, "TestUI2D", "mono_tone", ST_UI | ST_EVERYONE);
	registerSoundEffect(mgr, "TestWorld3D", "stereo_tone", ST_WORLD | ST_EVERYONE, 50.0f, 600.0f);
	registerStreamEvent(mgr, "TestSpeech", "speech_tone.wav", AT_Streaming);
	registerStreamEvent(mgr, "TestMusic1", "music_track.wav", AT_Music);
	registerStreamEvent(mgr, "TestMusic2", "music_track.wav", AT_Music);
	mgr->addTrackName(AsciiString("TestMusic1"));
	mgr->addTrackName(AsciiString("TestMusic2"));

	// Verify file length query
	const std::string monoPath = (tmp.dir / "Sounds" / "mono_tone.wav").string();
	const Real lenMS = mgr->getFileLengthMS(AsciiString(monoPath.c_str()));
	assert(lenMS > 1500.0f && lenMS < 2500.0f);

	// Listener position & orientation
	Coord3D listenerPos{ 100.0f, 200.0f, 50.0f };
	Coord3D listenerOrient{ 0.0f, 1.0f, 0.0f };
	mgr->setListenerPosition(&listenerPos, &listenerOrient);
	assert(mgr->getListenerPosition()->x == 100.0f);
	assert(mgr->getListenerPosition()->y == 200.0f);
	assert(mgr->getListenerPosition()->z == 50.0f);

	// 1) Play 2D sound
	AudioEventRTS uiEvent("TestUI2D");
	const AudioHandle h2d = mgr->addAudioEvent(&uiEvent);
	assert(h2d >= AHSV_FirstHandle);

	// 2) Play 3D positional sound (uses stereo WAV to also exercise mono downmix)
	Coord3D sourcePos{ 140.0f, 220.0f, 50.0f };
	AudioEventRTS worldEvent("TestWorld3D", &sourcePos);
	const AudioHandle h3d = mgr->addAudioEvent(&worldEvent);
	assert(h3d >= AHSV_FirstHandle);

	// 3) Play Speech stream
	AudioEventRTS speechEvent("TestSpeech");
	const AudioHandle hSpeech = mgr->addAudioEvent(&speechEvent);
	assert(hSpeech >= AHSV_FirstHandle);

	// 4) Play Music track
	AudioEventRTS musicEvent("TestMusic1");
	const AudioHandle hMusic = mgr->addAudioEvent(&musicEvent);
	assert(hMusic >= AHSV_FirstHandle);

	// Process queued requests and verify active playback
	mgr->update();
	assert(mgr->isCurrentlyPlaying(h2d));
	assert(mgr->isCurrentlyPlaying(h3d));
	assert(mgr->has3DSound(h3d));
	assert(mgr->isCurrentlyPlaying(hSpeech));
	assert(mgr->isCurrentlyPlaying(hMusic));
	assert(mgr->isMusicPlaying());
	assert(mgr->getMusicTrackName() == AsciiString("TestMusic1"));
	assert(mgr->has3DSensitiveStreamsPlaying());
	assert(mgr->getActive2DSoundCount() == 1);
	assert(mgr->getActive3DSoundCount() == 1);
	assert(mgr->getActiveStreamCount() == 2);

	// 5) Volume adjustments & hardware/surround toggles
	mgr->setVolume(0.5f, static_cast<AudioAffect>(AudioAffect_Sound | AudioAffect_SystemSetting));
	mgr->setVolume(0.6f, static_cast<AudioAffect>(AudioAffect_Sound3D | AudioAffect_SystemSetting));
	mgr->setVolume(0.4f, static_cast<AudioAffect>(AudioAffect_Music | AudioAffect_SystemSetting));
	mgr->setVolume(0.7f, static_cast<AudioAffect>(AudioAffect_Speech | AudioAffect_SystemSetting));
	assert(std::fabs(mgr->getVolume(AudioAffect_Sound) - 0.5f) < 1e-4f);
	assert(std::fabs(mgr->getVolume(AudioAffect_Sound3D) - 0.6f) < 1e-4f);
	assert(std::fabs(mgr->getVolume(AudioAffect_Music) - 0.4f) < 1e-4f);
	assert(std::fabs(mgr->getVolume(AudioAffect_Speech) - 0.7f) < 1e-4f);

	mgr->setAudioEventVolumeOverride(AsciiString("TestUI2D"), 0.25f);
	mgr->setHardwareAccelerated(TRUE);
	assert(mgr->getHardwareAccelerated());
	mgr->setSpeakerSurround(TRUE);
	assert(mgr->getSpeakerSurround());
	mgr->update();

	// 6) Focus loss / regain
	mgr->loseFocus();
	assert(mgr->getVolume(AudioAffect_Sound) == 0.0f);
	assert(mgr->getVolume(AudioAffect_Music) == 0.0f);
	mgr->regainFocus();
	assert(std::fabs(mgr->getVolume(AudioAffect_Sound) - 0.5f) < 1e-4f);
	assert(std::fabs(mgr->getVolume(AudioAffect_Music) - 0.4f) < 1e-4f);

	// 7) Pause & resume
	mgr->pauseAudio(AudioAffect_All);
	mgr->update();
	assert(mgr->isCurrentlyPlaying(h2d));
	assert(mgr->isCurrentlyPlaying(h3d));
	assert(mgr->isMusicPlaying());
	mgr->resumeAudio(AudioAffect_All);
	mgr->update();

	// 8) Music fade-out via AHSV_StopTheMusicFade
	mgr->removeAudioEvent(AHSV_StopTheMusicFade);
	mgr->update(); // moves music from m_playingStreams to m_fadingAudio
	assert(!mgr->isMusicPlaying());
	for (Int i = 0; i < 6; ++i)
	{
		mgr->update();
	}

	// 9) Debug display (in debug/internal builds)
#if defined(_DEBUG) || defined(_INTERNAL)
	mgr->audioDebugDisplay(nullptr, nullptr, nullptr);
#endif

	// 10) Stop remaining audio & verify cleanup
	mgr->stopAudio(AudioAffect_All);
	assert(!mgr->isCurrentlyPlaying(h2d));
	assert(!mgr->isCurrentlyPlaying(h3d));
	assert(!mgr->isCurrentlyPlaying(hSpeech));
	mgr->update();
	assert(mgr->getActive2DSoundCount() == 0);
	assert(mgr->getActive3DSoundCount() == 0);
	assert(mgr->getActiveStreamCount() == 0);

	mgr->reset();
	delete mgr;
	assert(TheAudio == nullptr);
}

} // namespace

int main()
{
	// Default to OpenAL Soft's deterministic null driver in headless CI unless overridden.
	const char *origDrivers = std::getenv("ALSOFT_DRIVERS");
	const std::string savedDrivers = origDrivers ? origDrivers : "";
	if (!origDrivers)
	{
		setenv("ALSOFT_DRIVERS", "null", 1);
	}

	initMemoryManager();

	TheNameKeyGenerator = NEW NameKeyGenerator;
	TheNameKeyGenerator->init();
	TheLocalFileSystem = NEW TestLocalFileSystem;
	TheArchiveFileSystem = NEW TestArchiveFileSystem;
	TheFileSystem = NEW FileSystem;

	{
		TempDirGuard tmp;
		const GeneratedWav monoWavShort = generateSineWav(22050, 1, 250, 440.0f);
		const GeneratedWav stereoWavShort = generateSineWav(44100, 2, 500, 440.0f);
		const GeneratedWav monoWavLong = generateSineWav(22050, 1, 2000, 440.0f);
		const GeneratedWav stereoWavLong = generateSineWav(44100, 2, 2000, 440.0f);

		// Write short tone first for exact decoder verification
		writeFileBytes(tmp.dir / "Sounds" / "mono_tone.wav", monoWavShort.wavBytes);
		testDecoder(tmp, monoWavShort, stereoWavShort);

		// Write longer 2-second WAVs so sources remain actively playing across update() calls
		writeFileBytes(tmp.dir / "Sounds" / "mono_tone.wav", monoWavLong.wavBytes);
		writeFileBytes(tmp.dir / "Sounds" / "stereo_tone.wav", stereoWavLong.wavBytes);
		writeFileBytes(tmp.dir / "Speech" / "speech_tone.wav", monoWavLong.wavBytes);
		writeFileBytes(tmp.dir / "Tracks" / "music_track.wav", stereoWavLong.wavBytes);

		// Exercise real OpenAL Soft path (null driver in CI)
		exerciseAudioManager(tmp, FALSE);

		// Also verify graceful virtual software fallback when no OpenAL device is available
		exerciseAudioManager(tmp, TRUE);
	}

	delete TheFileSystem;
	TheFileSystem = nullptr;
	delete TheArchiveFileSystem;
	TheArchiveFileSystem = nullptr;
	delete TheLocalFileSystem;
	TheLocalFileSystem = nullptr;
	delete TheNameKeyGenerator;
	TheNameKeyGenerator = nullptr;

	shutdownMemoryManager();
	assert(!isMemoryManagerOfficiallyInited());

	if (origDrivers)
	{
		setenv("ALSOFT_DRIVERS", savedDrivers.c_str(), 1);
	}
	else
	{
		unsetenv("ALSOFT_DRIVERS");
	}

	std::printf("test_openal_audio: ALL TESTS PASSED\n");
	return 0;
}
