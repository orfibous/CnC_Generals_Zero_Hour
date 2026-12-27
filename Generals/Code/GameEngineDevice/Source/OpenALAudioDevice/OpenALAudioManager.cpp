/*
**	Command & Conquer Generals(tm)
**	Copyright 2025 Electronic Arts Inc.
**
**	This program is free software: you can redistribute it and/or modify
**	it under the terms of the GNU General Public License as published by
**	the Free Software Foundation, either version 3 of the License, or
**	(at your option) any later version.
**
**	This program is distributed in the hope that it will be useful,
**	but WITHOUT ANY WARRANTY; without even the implied warranty of
**	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
**	GNU General Public License for more details.
**
**	You should have received a copy of the GNU General Public License
**	along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

// FILE: OpenALAudioManager.cpp ///////////////////////////////////////////////////////////////////
// OpenAL Soft + FFmpeg implementation of AudioManager for Linux Native port.
///////////////////////////////////////////////////////////////////////////////////////////////////

#include <AL/al.h>
#include <AL/alc.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

#include "OpenALAudioDevice/OpenALAudioManager.h"
#include "OpenALAudioDevice/OpenALAudioDecoder.h"

#include "Common/AudioAffect.h"
#include "Common/AudioEventInfo.h"
#include "Common/AudioEventRTS.h"
#include "Common/AudioHandleSpecialValues.h"
#include "Common/AudioRequest.h"
#include "Common/AudioSettings.h"
#include "Common/FileSystem.h"
#include "Common/GameCommon.h"
#include "Common/GameMusic.h"
#include "Common/GameSounds.h"
#include "Common/GlobalData.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"

#include "GameClient/DebugDisplay.h"
#include "GameClient/VideoPlayer.h"
#include "GameClient/View.h"

#include "GameLogic/PartitionManager.h"
#include "GameLogic/TerrainLogic.h"

static_assert(sizeof(ALuint) == sizeof(UnsignedInt), "ALuint must fit in UnsignedInt");

namespace
{

constexpr Int kDefault2DSamples = 16;
constexpr Int kDefault3DSamples = 32;
constexpr Int kDefaultStreams = 4;
constexpr Int kDefaultFadeFrames = 30;
constexpr UnsignedInt kDefaultMaxCacheBytes = 16u * 1024u * 1024u;
constexpr Real kDefaultMinRange = 50.0f;
constexpr Real kDefaultMaxRange = 1000.0f;

Real clampGain(Real v)
{
	if (v < 0.0f)
	{
		return 0.0f;
	}
	if (v > 1.0f)
	{
		return 1.0f;
	}
	return v;
}

Real clampPitch(Real v)
{
	if (v <= 0.0f)
	{
		return 1.0f;
	}
	if (v < 0.1f)
	{
		return 0.1f;
	}
	if (v > 4.0f)
	{
		return 4.0f;
	}
	return v;
}

std::string makeCacheKey(const AsciiString &filename, Bool forceMono)
{
	std::string key(filename.str());
	std::transform(key.begin(), key.end(), key.begin(), [](unsigned char c) {
		if (c == '\\')
		{
			return static_cast<char>('/');
		}
		return static_cast<char>(std::tolower(c));
	});
	key += forceMono ? "|M" : "|S";
	return key;
}

AsciiString getPortionFilename(AudioEventRTS *event)
{
	if (!event)
	{
		return AsciiString::TheEmptyString;
	}
	switch (event->getNextPlayPortion())
	{
		case PP_Attack:
			return event->getAttackFilename();
		case PP_Sound:
			return event->getFilename();
		case PP_Decay:
			return event->getDecayFilename();
		case PP_Done:
		default:
			return AsciiString::TheEmptyString;
	}
}

/// Safe SoundManager derivative that initializes all sample counters cleanly
/// and avoids null-dereferencing ThePlayerList / ThePartitionManager in headless
/// or menu contexts.
class OpenALSoundManager : public SoundManager
{
public:
	OpenALSoundManager()
	{
		m_num2DSamples = 0;
		m_num3DSamples = 0;
		m_numPlaying2DSamples = 0;
		m_numPlaying3DSamples = 0;
	}

	virtual Bool canPlayNow(AudioEventRTS *event) override
	{
		if (ThePlayerList && ThePlayerList->getLocalPlayer() && ThePartitionManager)
		{
			return SoundManager::canPlayNow(event);
		}

		if (!event || !event->getAudioEventInfo() || !TheAudio)
		{
			return FALSE;
		}

		const AudioEventInfo *info = event->getAudioEventInfo();
		if (event->isPositionalAudio() &&
			!BitTest(info->m_type, ST_GLOBAL) &&
			info->m_priority != AP_CRITICAL)
		{
			const Coord3D *pos = event->getCurrentPosition();
			if (pos && info->m_maxDistance > 0.0f)
			{
				Coord3D distance = *TheAudio->getListenerPosition();
				distance.sub(pos);
				if (distance.length() >= info->m_maxDistance)
				{
					return FALSE;
				}
			}
		}

		if (violatesVoice(event))
		{
			return isInterrupting(event);
		}

		if (TheAudio->doesViolateLimit(event))
		{
			return FALSE;
		}
		if (isInterrupting(event))
		{
			return TRUE;
		}

		if (event->isPositionalAudio())
		{
			if (m_numPlaying3DSamples < m_num3DSamples)
			{
				return TRUE;
			}
		}
		else
		{
			if (m_numPlaying2DSamples < m_num2DSamples)
			{
				return TRUE;
			}
		}

		if (TheAudio->isPlayingLowerPriority(event))
		{
			return TRUE;
		}

		if (isInterrupting(event))
		{
			return TheAudio->isPlayingAlready(event);
		}

		return FALSE;
	}
};

} // namespace

//=================================================================================================
// OpenALBufferCache
//=================================================================================================

OpenALBufferCache::OpenALBufferCache() = default;

OpenALBufferCache::~OpenALBufferCache()
{
	clearAll();
}

void OpenALBufferCache::setMaxSize(UnsignedInt size)
{
	std::lock_guard<std::mutex> lock(m_mutex);
	m_maxSize = (size > 0) ? size : kDefaultMaxCacheBytes;
}

void OpenALBufferCache::setVirtualMode(Bool isVirtual)
{
	std::lock_guard<std::mutex> lock(m_mutex);
	m_virtualMode = isVirtual;
}

void OpenALBufferCache::setOwner(OpenALAudioManager *owner)
{
	std::lock_guard<std::mutex> lock(m_mutex);
	m_owner = owner;
}

void OpenALBufferCache::destroyEntry(OpenALCachedBuffer &entry)
{
	if (entry.m_openCount > 0 && m_owner)
	{
		m_owner->closeAnySamplesUsingFile(&entry);
	}

	if (!m_virtualMode && entry.m_alBuffer != 0)
	{
		ALuint buf = static_cast<ALuint>(entry.m_alBuffer);
		alDeleteBuffers(1, &buf);
		entry.m_alBuffer = 0;
	}

	entry.m_openCount = 0;
	entry.m_eventInfo = nullptr;
}

Bool OpenALBufferCache::freeEnoughSpace(UnsignedInt bytesNeeded, const AudioEventInfo *incomingInfo)
{
	if (m_maxSize == 0 || m_currentlyUsedSize + bytesNeeded <= m_maxSize)
	{
		return TRUE;
	}

	// Pass 1: Evict unreferenced entries in LRU order (smallest m_lastAccessSeq first).
	while (m_currentlyUsedSize + bytesNeeded > m_maxSize)
	{
		auto victim = m_entries.end();
		for (auto it = m_entries.begin(); it != m_entries.end(); ++it)
		{
			if (it->second.m_openCount == 0)
			{
				if (victim == m_entries.end() || it->second.m_lastAccessSeq < victim->second.m_lastAccessSeq)
				{
					victim = it;
				}
			}
		}

		if (victim == m_entries.end())
		{
			break;
		}

		const UnsignedInt freed = victim->second.m_byteSize;
		destroyEntry(victim->second);
		m_currentlyUsedSize = (m_currentlyUsedSize >= freed) ? (m_currentlyUsedSize - freed) : 0;
		m_entries.erase(victim);
	}

	// Pass 2: Evict active entries with strictly lower priority than the incoming event.
	if (incomingInfo && m_currentlyUsedSize + bytesNeeded > m_maxSize)
	{
		while (m_currentlyUsedSize + bytesNeeded > m_maxSize)
		{
			auto victim = m_entries.end();
			for (auto it = m_entries.begin(); it != m_entries.end(); ++it)
			{
				if (it->second.m_openCount > 0 &&
					it->second.m_eventInfo &&
					it->second.m_eventInfo->m_priority < incomingInfo->m_priority)
				{
					if (victim == m_entries.end() ||
						it->second.m_eventInfo->m_priority < victim->second.m_eventInfo->m_priority ||
						(it->second.m_eventInfo->m_priority == victim->second.m_eventInfo->m_priority &&
						 it->second.m_lastAccessSeq < victim->second.m_lastAccessSeq))
					{
						victim = it;
					}
				}
			}

			if (victim == m_entries.end())
			{
				break;
			}

			const UnsignedInt freed = victim->second.m_byteSize;
			destroyEntry(victim->second);
			m_currentlyUsedSize = (m_currentlyUsedSize >= freed) ? (m_currentlyUsedSize - freed) : 0;
			m_entries.erase(victim);
		}
	}

	// Allow a single large sample if the cache is completely empty.
	return (m_currentlyUsedSize + bytesNeeded <= m_maxSize) || m_entries.empty();
}

OpenALCachedBuffer *OpenALBufferCache::acquireBuffer(AudioEventRTS *event, Bool forceMono)
{
	if (!event)
	{
		return nullptr;
	}

	const AsciiString filename = getPortionFilename(event);
	if (filename.isEmpty())
	{
		return nullptr;
	}

	const std::string key = makeCacheKey(filename, forceMono);

	std::lock_guard<std::mutex> lock(m_mutex);
	auto found = m_entries.find(key);
	if (found != m_entries.end())
	{
		++found->second.m_openCount;
		found->second.m_lastAccessSeq = ++m_accessCounter;
		return &found->second;
	}

	DecodedAudioData decoded;
	if (!OpenALAudioDecoder::decodeFromPath(filename, decoded, forceMono) || !decoded.isValid())
	{
		return nullptr;
	}

	const UnsignedInt pcmBytes = decoded.byteSize();
	if (!freeEnoughSpace(pcmBytes, event->getAudioEventInfo()))
	{
		return nullptr;
	}

	OpenALCachedBuffer entry;
	entry.m_byteSize = pcmBytes;
	entry.m_durationMS = decoded.durationMS;
	entry.m_sampleRate = decoded.sampleRate;
	entry.m_channels = decoded.channels;
	entry.m_openCount = 1;
	entry.m_lastAccessSeq = ++m_accessCounter;
	entry.m_eventInfo = event->getAudioEventInfo();

	if (!m_virtualMode)
	{
		ALuint alBuf = 0;
		alGetError();
		alGenBuffers(1, &alBuf);
		if (alGetError() != AL_NO_ERROR || alBuf == 0)
		{
			return nullptr;
		}

		const ALenum format = (decoded.channels == 1) ? AL_FORMAT_MONO16 : AL_FORMAT_STEREO16;
		alBufferData(
			alBuf,
			format,
			decoded.samples.data(),
			static_cast<ALsizei>(pcmBytes),
			static_cast<ALsizei>(decoded.sampleRate));

		if (alGetError() != AL_NO_ERROR)
		{
			alDeleteBuffers(1, &alBuf);
			return nullptr;
		}

		entry.m_alBuffer = static_cast<UnsignedInt>(alBuf);
	}

	m_currentlyUsedSize += pcmBytes;
	auto inserted = m_entries.emplace(key, entry);
	return &inserted.first->second;
}

void OpenALBufferCache::releaseBuffer(OpenALCachedBuffer *buffer)
{
	if (!buffer)
	{
		return;
	}

	std::lock_guard<std::mutex> lock(m_mutex);
	for (auto &kv : m_entries)
	{
		if (&kv.second == buffer)
		{
			if (kv.second.m_openCount > 0)
			{
				--kv.second.m_openCount;
			}
			return;
		}
	}
}

void OpenALBufferCache::clearAll()
{
	std::lock_guard<std::mutex> lock(m_mutex);
	for (auto &kv : m_entries)
	{
		if (!m_virtualMode && kv.second.m_alBuffer != 0)
		{
			ALuint buf = static_cast<ALuint>(kv.second.m_alBuffer);
			alDeleteBuffers(1, &buf);
			kv.second.m_alBuffer = 0;
		}
		kv.second.m_openCount = 0;
	}
	m_entries.clear();
	m_currentlyUsedSize = 0;
}

Bool OpenALBufferCache::findDurationMS(const AsciiString &filename, Real &outDurationMS) const
{
	if (filename.isEmpty())
	{
		return FALSE;
	}

	std::lock_guard<std::mutex> lock(m_mutex);
	const std::string stereoKey = makeCacheKey(filename, FALSE);
	auto it = m_entries.find(stereoKey);
	if (it != m_entries.end())
	{
		outDurationMS = it->second.m_durationMS;
		return TRUE;
	}

	const std::string monoKey = makeCacheKey(filename, TRUE);
	it = m_entries.find(monoKey);
	if (it != m_entries.end())
	{
		outDurationMS = it->second.m_durationMS;
		return TRUE;
	}

	return FALSE;
}

//=================================================================================================
// OpenALAudioManager
//=================================================================================================

OpenALAudioManager::OpenALAudioManager()
{
	initDefaultAudioSettings();
	m_bufferCache = NEW OpenALBufferCache;
	m_bufferCache->setOwner(this);
}

OpenALAudioManager::~OpenALAudioManager()
{
	releaseHandleForBink();
	closeDevice();

	delete m_bufferCache;
	m_bufferCache = nullptr;

	if (TheAudio == this)
	{
		TheAudio = NULL;
	}
}

void OpenALAudioManager::initDefaultAudioSettings()
{
	if (!m_audioSettings)
	{
		return;
	}

	m_audioSettings->m_audioRoot = AsciiString("Data\\Audio");
	m_audioSettings->m_soundsFolder = AsciiString("Sounds");
	m_audioSettings->m_musicFolder = AsciiString("Tracks");
	m_audioSettings->m_streamingFolder = AsciiString("Speech");
	m_audioSettings->m_soundsExtension = AsciiString("wav");
	m_audioSettings->m_useDigital = TRUE;
	m_audioSettings->m_useMidi = FALSE;
	m_audioSettings->m_outputRate = 44100;
	m_audioSettings->m_outputBits = 16;
	m_audioSettings->m_outputChannels = 2;
	m_audioSettings->m_sampleCount2D = kDefault2DSamples;
	m_audioSettings->m_sampleCount3D = kDefault3DSamples;
	m_audioSettings->m_streamCount = kDefaultStreams;
	m_audioSettings->m_globalMinRange = static_cast<Int>(kDefaultMinRange);
	m_audioSettings->m_globalMaxRange = static_cast<Int>(kDefaultMaxRange);
	m_audioSettings->m_drawableAmbientFrames = 30;
	m_audioSettings->m_fadeAudioFrames = kDefaultFadeFrames;
	m_audioSettings->m_maxCacheSize = kDefaultMaxCacheBytes;
	m_audioSettings->m_minVolume = 0.01f;
	m_audioSettings->m_relative2DVolume = 0.0f;
	m_audioSettings->m_defaultSoundVolume = 0.75f;
	m_audioSettings->m_default3DSoundVolume = 0.75f;
	m_audioSettings->m_defaultSpeechVolume = 0.55f;
	m_audioSettings->m_defaultMusicVolume = 0.55f;
	m_audioSettings->m_defaultSpeakerType2D = 0;
	m_audioSettings->m_defaultSpeakerType3D = 2;
	m_audioSettings->m_preferredSoundVolume = 0.75f;
	m_audioSettings->m_preferred3DSoundVolume = 0.75f;
	m_audioSettings->m_preferredSpeechVolume = 0.55f;
	m_audioSettings->m_preferredMusicVolume = 0.55f;
	m_audioSettings->m_microphoneDesiredHeightAboveTerrain = 100.0f;
	m_audioSettings->m_microphoneMaxPercentageBetweenGroundAndCamera = 0.5f;
	m_audioSettings->m_zoomMinDistance = 100.0f;
	m_audioSettings->m_zoomMaxDistance = 400.0f;
	m_audioSettings->m_zoomSoundVolumePercentageAmount = 0.0f;
	m_zoomVolume = 1.0f;
}

#if defined(_DEBUG) || defined(_INTERNAL)
void OpenALAudioManager::audioDebugDisplay(DebugDisplayInterface *dd, void * /*userData*/, FILE *fp)
{
	const char *renderer = "OpenAL Soft (Virtual)";
	const char *version = "N/A";
	if (!m_virtualMode && m_alContext)
	{
		const ALchar *r = alGetString(AL_RENDERER);
		const ALchar *v = alGetString(AL_VERSION);
		if (r)
		{
			renderer = reinterpret_cast<const char *>(r);
		}
		if (v)
		{
			version = reinterpret_cast<const char *>(v);
		}
	}

	auto emit = [&](const char *line) {
		if (dd)
		{
			dd->printf(const_cast<Char *>("%s"), line);
		}
		if (fp)
		{
			std::fputs(line, fp);
		}
	};

	char buf[256];
	std::snprintf(buf, sizeof(buf), "OpenAL Audio: %s (%s)\n", renderer, version);
	emit(buf);

	if (m_bufferCache)
	{
		std::snprintf(
			buf,
			sizeof(buf),
			"Cache Usage: %u / %u bytes\n",
			m_bufferCache->getCurrentlyUsedSize(),
			m_bufferCache->getMaxSize());
		emit(buf);
	}

	std::snprintf(
		buf,
		sizeof(buf),
		"Active: 2D=%zu/%u  3D=%zu/%u  Streams=%zu/%u\n",
		m_playingSounds.size(),
		m_num2DSamples,
		m_playing3DSounds.size(),
		m_num3DSamples,
		m_playingStreams.size(),
		m_numStreams);
	emit(buf);

	std::snprintf(
		buf,
		sizeof(buf),
		"Volume: Sound=%d%%  3D=%d%%  Speech=%d%%  Music=%d%%\n",
		REAL_TO_INT(m_soundVolume * 100.0f),
		REAL_TO_INT(m_sound3DVolume * 100.0f),
		REAL_TO_INT(m_speechVolume * 100.0f),
		REAL_TO_INT(m_musicVolume * 100.0f));
	emit(buf);
}
#endif

//-------------------------------------------------------------------------------------------------
void OpenALAudioManager::init()
{
	// Load INI audio definitions when TheFileSystem and AudioSettings.ini are present;
	// otherwise initialize cleanly in standalone/headless mode using default settings.
	if (TheFileSystem && TheFileSystem->doesFileExist("Data\\INI\\AudioSettings.ini"))
	{
		AudioManager::init();
	}
	else
	{
		if (!m_music)
		{
			m_music = NEW MusicManager;
		}
		if (!m_sound)
		{
			m_sound = NEW OpenALSoundManager;
		}

		m_systemMusicVolume = getAudioSettings() ? getAudioSettings()->m_preferredMusicVolume : 0.55f;
		m_systemSoundVolume = getAudioSettings() ? getAudioSettings()->m_preferredSoundVolume : 0.75f;
		m_systemSound3DVolume = getAudioSettings() ? getAudioSettings()->m_preferred3DSoundVolume : 0.75f;
		m_systemSpeechVolume = getAudioSettings() ? getAudioSettings()->m_preferredSpeechVolume : 0.55f;

		m_scriptMusicVolume = 1.0f;
		m_scriptSoundVolume = 1.0f;
		m_scriptSound3DVolume = 1.0f;
		m_scriptSpeechVolume = 1.0f;

		m_musicVolume = m_systemMusicVolume;
		m_soundVolume = m_systemSoundVolume;
		m_sound3DVolume = m_systemSound3DVolume;
		m_speechVolume = m_systemSpeechVolume;
	}

	// Ensure m_sound always uses the safe, zero-initialized OpenALSoundManager.
	delete m_sound;
	m_sound = NEW OpenALSoundManager;

	openDevice();

	if (m_bufferCache && getAudioSettings())
	{
		m_bufferCache->setMaxSize(getAudioSettings()->m_maxCacheSize);
	}
}

//-------------------------------------------------------------------------------------------------
void OpenALAudioManager::postProcessLoad()
{
	AudioManager::postProcessLoad();
}

//-------------------------------------------------------------------------------------------------
void OpenALAudioManager::reset()
{
	AudioManager::reset();
	stopAllAudioImmediately();
	removeAllAudioRequests();
	if (m_sound)
	{
		m_sound->reset();
	}
}

//-------------------------------------------------------------------------------------------------
void OpenALAudioManager::update()
{
	if (TheTacticalView && TheTerrainLogic && TheAudio)
	{
		AudioManager::update();
	}

	setDeviceListenerPosition();
	processRequestList();
	processPlayingList();
	processFadingList();
	processStoppedList();
}

//-------------------------------------------------------------------------------------------------
void OpenALAudioManager::loseFocus(void)
{
	if (m_savedValues != NULL)
	{
		return;
	}

	AudioManager::loseFocus();
	applyAllPlayingVolumes();
}

//-------------------------------------------------------------------------------------------------
void OpenALAudioManager::regainFocus(void)
{
	if (m_savedValues == NULL)
	{
		return;
	}

	AudioManager::regainFocus();
	applyAllPlayingVolumes();
}

//-------------------------------------------------------------------------------------------------
void OpenALAudioManager::openDevice(void)
{
	if (m_deviceOpen)
	{
		return;
	}

	if (TheGlobalData && !TheGlobalData->m_audioOn)
	{
		setOn(FALSE, AudioAffect_All);
		return;
	}

	m_selectedSpeakerType = translateSpeakerTypeToUnsignedInt(m_prefSpeaker);

	ALCdevice *device = m_forceVirtualMode ? nullptr : alcOpenDevice(nullptr);
	ALCcontext *context = nullptr;

	if (device)
	{
		context = alcCreateContext(device, nullptr);
		if (!context || !alcMakeContextCurrent(context))
		{
			if (context)
			{
				alcDestroyContext(context);
				context = nullptr;
			}
			alcCloseDevice(device);
			device = nullptr;
		}
	}

	if (device && context)
	{
		m_alDevice = device;
		m_alContext = context;
		m_virtualMode = FALSE;
		alDistanceModel(AL_INVERSE_DISTANCE_CLAMPED);
		alListenerf(AL_GAIN, 1.0f);
	}
	else
	{
		// Graceful headless / no-audio-hardware fallback: run in virtual software mode.
		m_alDevice = nullptr;
		m_alContext = nullptr;
		m_virtualMode = TRUE;
	}

	m_deviceOpen = TRUE;
	if (m_bufferCache)
	{
		m_bufferCache->setVirtualMode(m_virtualMode);
	}

	buildProviderList();

	UnsignedInt prefNdx = getProviderIndex(m_pref3DProvider);
	if (prefNdx == PROVIDER_ERROR && !m_providers.empty())
	{
		prefNdx = 0;
	}
	selectProvider(prefNdx);
	refreshCachedVariables();
	setDeviceListenerPosition();
}

//-------------------------------------------------------------------------------------------------
void OpenALAudioManager::closeDevice(void)
{
	if (!m_deviceOpen && !m_alDevice && !m_alContext)
	{
		stopAllAudioImmediately();
		removeAllAudioRequests();
		return;
	}

	freeAllSources();
	removeAllAudioRequests();

	if (m_bufferCache)
	{
		m_bufferCache->clearAll();
	}

	unselectProvider();

	if (m_alContext)
	{
		auto *ctx = static_cast<ALCcontext *>(m_alContext);
		if (alcGetCurrentContext() == ctx)
		{
			alcMakeContextCurrent(nullptr);
		}
		alcDestroyContext(ctx);
		m_alContext = nullptr;
	}

	if (m_alDevice)
	{
		alcCloseDevice(static_cast<ALCdevice *>(m_alDevice));
		m_alDevice = nullptr;
	}

	m_deviceOpen = FALSE;
	m_virtualMode = FALSE;
}

//-------------------------------------------------------------------------------------------------
void OpenALAudioManager::buildProviderList()
{
	m_providers.clear();
	m_providers.push_back(AsciiString("OpenAL Soft"));

	if (alcIsExtensionPresent(nullptr, "ALC_ENUMERATE_ALL_EXT"))
	{
		const ALCchar *devList = alcGetString(nullptr, ALC_ALL_DEVICES_SPECIFIER);
		while (devList && *devList != '\0')
		{
			AsciiString devName(devList);
			if (devName != AsciiString("OpenAL Soft"))
			{
				m_providers.push_back(devName);
			}
			devList += std::strlen(devList) + 1;
		}
	}
}

//-------------------------------------------------------------------------------------------------
void OpenALAudioManager::initSourcePools()
{
	const Int count2D = (getAudioSettings() && getAudioSettings()->m_sampleCount2D > 0)
		? getAudioSettings()->m_sampleCount2D
		: kDefault2DSamples;
	const Int count3D = (getAudioSettings() && getAudioSettings()->m_sampleCount3D > 0)
		? getAudioSettings()->m_sampleCount3D
		: kDefault3DSamples;
	const Int countStreams = (getAudioSettings() && getAudioSettings()->m_streamCount > 0)
		? getAudioSettings()->m_streamCount
		: kDefaultStreams;

	auto allocatePool = [&](Int targetCount, std::list<UnsignedInt> &pool, UnsignedInt &outCount) {
		outCount = 0;
		for (Int i = 0; i < targetCount; ++i)
		{
			if (m_virtualMode)
			{
				pool.push_back(m_nextVirtualSourceId++);
				++outCount;
			}
			else
			{
				ALuint src = 0;
				alGetError();
				alGenSources(1, &src);
				if (alGetError() == AL_NO_ERROR && src != 0)
				{
					pool.push_back(static_cast<UnsignedInt>(src));
					++outCount;
				}
				else
				{
					break;
				}
			}
		}
	};

	allocatePool(count2D, m_available2DSources, m_num2DSamples);
	allocatePool(count3D, m_available3DSources, m_num3DSamples);
	allocatePool(countStreams, m_availableStreamSources, m_numStreams);
}

//-------------------------------------------------------------------------------------------------
void OpenALAudioManager::freeAllSources()
{
	stopAllAudioImmediately();

	auto deletePool = [&](std::list<UnsignedInt> &pool) {
		if (!m_virtualMode)
		{
			for (UnsignedInt srcId : pool)
			{
				if (srcId != 0)
				{
					ALuint src = static_cast<ALuint>(srcId);
					alSourceStop(src);
					alSourcei(src, AL_BUFFER, 0);
					alDeleteSources(1, &src);
				}
			}
		}
		pool.clear();
	};

	deletePool(m_available2DSources);
	deletePool(m_available3DSources);
	deletePool(m_availableStreamSources);

	m_num2DSamples = 0;
	m_num3DSamples = 0;
	m_numStreams = 0;
}

//-------------------------------------------------------------------------------------------------
void OpenALAudioManager::stopAudio(AudioAffect which)
{
	auto stopEntry = [&](OpenALPlayingAudio *playing) {
		if (!playing)
		{
			return;
		}
		if (!m_virtualMode && playing->m_source != 0)
		{
			alSourceStop(static_cast<ALuint>(playing->m_source));
		}
		playing->m_status = OAL_PS_Stopped;
		playing->m_requestStop = TRUE;
	};

	if (BitTest(which, AudioAffect_Sound))
	{
		for (OpenALPlayingAudio *playing : m_playingSounds)
		{
			stopEntry(playing);
		}
	}

	if (BitTest(which, AudioAffect_Sound3D))
	{
		for (OpenALPlayingAudio *playing : m_playing3DSounds)
		{
			stopEntry(playing);
		}
	}

	if (BitTest(which, AudioAffect_Speech | AudioAffect_Music))
	{
		for (OpenALPlayingAudio *playing : m_playingStreams)
		{
			if (!playing || !playing->m_audioEventRTS || !playing->m_audioEventRTS->getAudioEventInfo())
			{
				continue;
			}
			const AudioType st = playing->m_audioEventRTS->getAudioEventInfo()->m_soundType;
			if (st == AT_Music && !BitTest(which, AudioAffect_Music))
			{
				continue;
			}
			if (st != AT_Music && !BitTest(which, AudioAffect_Speech))
			{
				continue;
			}
			stopEntry(playing);
		}
	}
}

//-------------------------------------------------------------------------------------------------
void OpenALAudioManager::pauseAudio(AudioAffect which)
{
	auto pauseEntry = [&](OpenALPlayingAudio *playing) {
		if (!playing || playing->m_status != OAL_PS_Playing)
		{
			return;
		}
		if (!m_virtualMode && playing->m_source != 0)
		{
			alSourcePause(static_cast<ALuint>(playing->m_source));
		}
		playing->m_status = OAL_PS_Paused;
	};

	if (BitTest(which, AudioAffect_Sound))
	{
		for (OpenALPlayingAudio *playing : m_playingSounds)
		{
			pauseEntry(playing);
		}
	}

	if (BitTest(which, AudioAffect_Sound3D))
	{
		for (OpenALPlayingAudio *playing : m_playing3DSounds)
		{
			pauseEntry(playing);
		}
	}

	if (BitTest(which, AudioAffect_Speech | AudioAffect_Music))
	{
		for (OpenALPlayingAudio *playing : m_playingStreams)
		{
			if (!playing || !playing->m_audioEventRTS || !playing->m_audioEventRTS->getAudioEventInfo())
			{
				continue;
			}
			const AudioType st = playing->m_audioEventRTS->getAudioEventInfo()->m_soundType;
			if (st == AT_Music && !BitTest(which, AudioAffect_Music))
			{
				continue;
			}
			if (st != AT_Music && !BitTest(which, AudioAffect_Speech))
			{
				continue;
			}
			pauseEntry(playing);
		}
	}

	// Drop queued AR_Play requests on pause (matches MilesAudioManager).
	for (auto it = m_audioRequests.begin(); it != m_audioRequests.end(); )
	{
		AudioRequest *req = *it;
		if (req && req->m_request == AR_Play)
		{
			if (req->m_usePendingEvent && req->m_pendingEvent)
			{
				releaseAudioEventRTS(req->m_pendingEvent);
			}
			releaseAudioRequest(req);
			it = m_audioRequests.erase(it);
		}
		else
		{
			++it;
		}
	}
}

//-------------------------------------------------------------------------------------------------
void OpenALAudioManager::resumeAudio(AudioAffect which)
{
	const auto now = std::chrono::steady_clock::now();
	auto resumeEntry = [&](OpenALPlayingAudio *playing) {
		if (!playing || playing->m_status != OAL_PS_Paused)
		{
			return;
		}
		if (!m_virtualMode && playing->m_source != 0)
		{
			alSourcePlay(static_cast<ALuint>(playing->m_source));
		}
		playing->m_status = OAL_PS_Playing;
		playing->m_lastTick = now;
	};

	if (BitTest(which, AudioAffect_Sound))
	{
		for (OpenALPlayingAudio *playing : m_playingSounds)
		{
			resumeEntry(playing);
		}
	}

	if (BitTest(which, AudioAffect_Sound3D))
	{
		for (OpenALPlayingAudio *playing : m_playing3DSounds)
		{
			resumeEntry(playing);
		}
	}

	if (BitTest(which, AudioAffect_Speech | AudioAffect_Music))
	{
		for (OpenALPlayingAudio *playing : m_playingStreams)
		{
			if (!playing || !playing->m_audioEventRTS || !playing->m_audioEventRTS->getAudioEventInfo())
			{
				continue;
			}
			const AudioType st = playing->m_audioEventRTS->getAudioEventInfo()->m_soundType;
			if (st == AT_Music && !BitTest(which, AudioAffect_Music))
			{
				continue;
			}
			if (st != AT_Music && !BitTest(which, AudioAffect_Speech))
			{
				continue;
			}
			resumeEntry(playing);
		}
	}
}

//-------------------------------------------------------------------------------------------------
void OpenALAudioManager::pauseAmbient(Bool shouldPause)
{
	m_ambientPaused = shouldPause;
}

//-------------------------------------------------------------------------------------------------
void OpenALAudioManager::killAudioEventImmediately(AudioHandle audioEvent)
{
	for (auto ait = m_audioRequests.begin(); ait != m_audioRequests.end(); ++ait)
	{
		AudioRequest *req = *ait;
		if (!req)
		{
			continue;
		}
		const Bool matches = (req->m_request == AR_Play && req->m_usePendingEvent &&
			req->m_pendingEvent && req->m_pendingEvent->getPlayingHandle() == audioEvent);
		if (matches)
		{
			releaseAudioEventRTS(req->m_pendingEvent);
			releaseAudioRequest(req);
			m_audioRequests.erase(ait);
			return;
		}
	}

	auto killInList = [&](std::list<OpenALPlayingAudio *> &list) -> Bool {
		for (auto it = list.begin(); it != list.end(); ++it)
		{
			OpenALPlayingAudio *audio = *it;
			if (audio && audio->m_audioEventRTS && audio->m_audioEventRTS->getPlayingHandle() == audioEvent)
			{
				releasePlayingAudio(audio);
				list.erase(it);
				return TRUE;
			}
		}
		return FALSE;
	};

	if (killInList(m_playing3DSounds))
	{
		return;
	}
	if (killInList(m_playingSounds))
	{
		return;
	}
	if (killInList(m_playingStreams))
	{
		return;
	}
	killInList(m_fadingAudio);
}

//-------------------------------------------------------------------------------------------------
void OpenALAudioManager::nextMusicTrack(void)
{
	AsciiString trackName;
	for (OpenALPlayingAudio *playing : m_playingStreams)
	{
		if (playing && playing->m_audioEventRTS &&
			playing->m_audioEventRTS->getAudioEventInfo() &&
			playing->m_audioEventRTS->getAudioEventInfo()->m_soundType == AT_Music)
		{
			trackName = playing->m_audioEventRTS->getEventName();
			break;
		}
	}

	removeAudioEvent(AHSV_StopTheMusic);
	trackName = nextTrackName(trackName);
	if (!trackName.isEmpty())
	{
		AudioEventRTS newTrack(trackName);
		addAudioEvent(&newTrack);
	}
}

//-------------------------------------------------------------------------------------------------
void OpenALAudioManager::prevMusicTrack(void)
{
	AsciiString trackName;
	for (OpenALPlayingAudio *playing : m_playingStreams)
	{
		if (playing && playing->m_audioEventRTS &&
			playing->m_audioEventRTS->getAudioEventInfo() &&
			playing->m_audioEventRTS->getAudioEventInfo()->m_soundType == AT_Music)
		{
			trackName = playing->m_audioEventRTS->getEventName();
			break;
		}
	}

	removeAudioEvent(AHSV_StopTheMusic);
	trackName = prevTrackName(trackName);
	if (!trackName.isEmpty())
	{
		AudioEventRTS newTrack(trackName);
		addAudioEvent(&newTrack);
	}
}

//-------------------------------------------------------------------------------------------------
Bool OpenALAudioManager::isMusicPlaying(void) const
{
	for (const OpenALPlayingAudio *playing : m_playingStreams)
	{
		if (playing && playing->m_status != OAL_PS_Stopped &&
			playing->m_audioEventRTS &&
			playing->m_audioEventRTS->getAudioEventInfo() &&
			playing->m_audioEventRTS->getAudioEventInfo()->m_soundType == AT_Music)
		{
			return TRUE;
		}
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
Bool OpenALAudioManager::hasMusicTrackCompleted(const AsciiString &trackName, Int numberOfTimes) const
{
	for (const OpenALPlayingAudio *playing : m_playingStreams)
	{
		if (playing && playing->m_audioEventRTS &&
			playing->m_audioEventRTS->getAudioEventInfo() &&
			playing->m_audioEventRTS->getAudioEventInfo()->m_soundType == AT_Music)
		{
			if (playing->m_audioEventRTS->getEventName() == trackName)
			{
				if (playing->m_completedLoops >= numberOfTimes)
				{
					return TRUE;
				}
			}
		}
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
AsciiString OpenALAudioManager::getMusicTrackName(void) const
{
	for (const AudioRequest *req : m_audioRequests)
	{
		if (req && req->m_request == AR_Play && req->m_usePendingEvent &&
			req->m_pendingEvent && req->m_pendingEvent->getAudioEventInfo() &&
			req->m_pendingEvent->getAudioEventInfo()->m_soundType == AT_Music)
		{
			return req->m_pendingEvent->getEventName();
		}
	}

	for (const OpenALPlayingAudio *playing : m_playingStreams)
	{
		if (playing && playing->m_status != OAL_PS_Stopped &&
			playing->m_audioEventRTS &&
			playing->m_audioEventRTS->getAudioEventInfo() &&
			playing->m_audioEventRTS->getAudioEventInfo()->m_soundType == AT_Music)
		{
			return playing->m_audioEventRTS->getEventName();
		}
	}

	return AsciiString::TheEmptyString;
}

//-------------------------------------------------------------------------------------------------
Bool OpenALAudioManager::isCurrentlyPlaying(AudioHandle handle)
{
	auto findActive = [&](const std::list<OpenALPlayingAudio *> &list) -> Bool {
		for (const OpenALPlayingAudio *playing : list)
		{
			if (playing && playing->m_status != OAL_PS_Stopped &&
				playing->m_audioEventRTS &&
				playing->m_audioEventRTS->getPlayingHandle() == handle)
			{
				return TRUE;
			}
		}
		return FALSE;
	};

	if (findActive(m_playingSounds) || findActive(m_playing3DSounds) || findActive(m_playingStreams))
	{
		return TRUE;
	}

	for (const AudioRequest *req : m_audioRequests)
	{
		if (req && req->m_usePendingEvent && req->m_pendingEvent &&
			req->m_pendingEvent->getPlayingHandle() == handle)
		{
			return TRUE;
		}
	}

	return FALSE;
}

//-------------------------------------------------------------------------------------------------
Bool OpenALAudioManager::has3DSound(AudioHandle handle) const
{
	for (const OpenALPlayingAudio *playing : m_playing3DSounds)
	{
		if (playing && playing->m_status != OAL_PS_Stopped &&
			playing->m_audioEventRTS &&
			playing->m_audioEventRTS->getPlayingHandle() == handle)
		{
			return TRUE;
		}
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
void OpenALAudioManager::notifyOfAudioCompletion(UnsignedInt audioCompleted, UnsignedInt flags)
{
	OpenALPlayingAudio *playing = findPlayingAudioFrom(audioCompleted, flags);
	if (!playing || !playing->m_audioEventRTS)
	{
		return;
	}

	const AudioEventInfo *info = playing->m_audioEventRTS->getAudioEventInfo();
	if (!info)
	{
		playing->m_status = OAL_PS_Stopped;
		return;
	}

	if (getDisallowSpeech() && info->m_soundType == AT_Streaming)
	{
		setDisallowSpeech(FALSE);
	}

	if (info->m_control & AC_LOOP)
	{
		if (playing->m_audioEventRTS->getNextPlayPortion() == PP_Attack)
		{
			playing->m_audioEventRTS->setNextPlayPortion(PP_Sound);
		}
		if (playing->m_audioEventRTS->getNextPlayPortion() == PP_Sound)
		{
			playing->m_audioEventRTS->decreaseLoopCount();
			if (startNextLoop(playing))
			{
				return;
			}
		}
	}

	playing->m_audioEventRTS->advanceNextPlayPortion();
	if (playing->m_audioEventRTS->getNextPlayPortion() != PP_Done)
	{
		if (playing->m_type == OAL_PAT_Sample)
		{
			if (m_bufferCache && playing->m_cachedBuffer)
			{
				m_bufferCache->releaseBuffer(playing->m_cachedBuffer);
				playing->m_cachedBuffer = nullptr;
			}
			if (playSample2D(playing->m_audioEventRTS, playing))
			{
				return;
			}
		}
		else if (playing->m_type == OAL_PAT_3DSample)
		{
			if (m_bufferCache && playing->m_cachedBuffer)
			{
				m_bufferCache->releaseBuffer(playing->m_cachedBuffer);
				playing->m_cachedBuffer = nullptr;
			}
			if (playSample3D(playing->m_audioEventRTS, playing))
			{
				return;
			}
		}
	}

	if (playing->m_type == OAL_PAT_Stream && info->m_soundType == AT_Music && !playing->m_requestStop)
	{
		++playing->m_completedLoops;
		playing->m_elapsedMS = 0.0f;
		playing->m_lastTick = std::chrono::steady_clock::now();
		if (!m_virtualMode && playing->m_source != 0)
		{
			alSourcePlay(static_cast<ALuint>(playing->m_source));
		}
		return;
	}

	playing->m_status = OAL_PS_Stopped;
}

//-------------------------------------------------------------------------------------------------
UnsignedInt OpenALAudioManager::getProviderCount(void) const
{
	return static_cast<UnsignedInt>(m_providers.size());
}

//-------------------------------------------------------------------------------------------------
AsciiString OpenALAudioManager::getProviderName(UnsignedInt providerNum) const
{
	if (providerNum < m_providers.size())
	{
		return m_providers[providerNum];
	}
	return AsciiString::TheEmptyString;
}

//-------------------------------------------------------------------------------------------------
UnsignedInt OpenALAudioManager::getProviderIndex(AsciiString providerName) const
{
	for (UnsignedInt i = 0; i < m_providers.size(); ++i)
	{
		if (m_providers[i] == providerName)
		{
			return i;
		}
	}
	return PROVIDER_ERROR;
}

//-------------------------------------------------------------------------------------------------
void OpenALAudioManager::selectProvider(UnsignedInt providerNdx)
{
	if (m_providers.empty())
	{
		m_selectedProvider = PROVIDER_ERROR;
		return;
	}

	if (providerNdx >= m_providers.size())
	{
		providerNdx = 0;
	}

	if (providerNdx == m_selectedProvider && (m_num2DSamples > 0 || m_num3DSamples > 0))
	{
		return;
	}

	if (m_selectedProvider != PROVIDER_ERROR)
	{
		freeAllSources();
		unselectProvider();
	}

	m_selectedProvider = providerNdx;
	initSourcePools();
	setSpeakerType(m_selectedSpeakerType);

	if (TheVideoPlayer)
	{
		TheVideoPlayer->notifyVideoPlayerOfNewProvider(TRUE);
	}
}

//-------------------------------------------------------------------------------------------------
void OpenALAudioManager::unselectProvider(void)
{
	if (m_selectedProvider == PROVIDER_ERROR)
	{
		return;
	}

	if (TheVideoPlayer)
	{
		TheVideoPlayer->notifyVideoPlayerOfNewProvider(FALSE);
	}

	m_selectedProvider = PROVIDER_ERROR;
}

//-------------------------------------------------------------------------------------------------
UnsignedInt OpenALAudioManager::getSelectedProvider(void) const
{
	return m_selectedProvider;
}

//-------------------------------------------------------------------------------------------------
void OpenALAudioManager::setSpeakerType(UnsignedInt speakerType)
{
	m_selectedSpeakerType = speakerType;
}

//-------------------------------------------------------------------------------------------------
UnsignedInt OpenALAudioManager::getSpeakerType(void)
{
	return m_selectedSpeakerType;
}

//-------------------------------------------------------------------------------------------------
UnsignedInt OpenALAudioManager::getNum2DSamples(void) const
{
	return m_num2DSamples;
}

//-------------------------------------------------------------------------------------------------
UnsignedInt OpenALAudioManager::getNum3DSamples(void) const
{
	return m_num3DSamples;
}

//-------------------------------------------------------------------------------------------------
UnsignedInt OpenALAudioManager::getNumStreams(void) const
{
	return m_numStreams;
}

//-------------------------------------------------------------------------------------------------
Bool OpenALAudioManager::doesViolateLimit(AudioEventRTS *event) const
{
	if (!event || !event->getAudioEventInfo())
	{
		return FALSE;
	}

	const Int limit = event->getAudioEventInfo()->m_limit;
	if (limit == 0)
	{
		return FALSE;
	}

	Int totalCount = 0;
	Int totalRequestCount = 0;

	const auto &activeList = event->isPositionalAudio() ? m_playing3DSounds : m_playingSounds;
	for (const OpenALPlayingAudio *playing : activeList)
	{
		if (playing && playing->m_status != OAL_PS_Stopped &&
			playing->m_audioEventRTS &&
			playing->m_audioEventRTS->getEventName() == event->getEventName())
		{
			if (totalCount == 0)
			{
				event->setHandleToKill(playing->m_audioEventRTS->getPlayingHandle());
			}
			++totalCount;
		}
	}

	for (const AudioRequest *req : m_audioRequests)
	{
		if (req && req->m_usePendingEvent && req->m_pendingEvent &&
			req->m_pendingEvent->getEventName() == event->getEventName())
		{
			++totalRequestCount;
			++totalCount;
		}
	}

	if (event->getAudioEventInfo()->m_control & AC_INTERRUPT)
	{
		if (totalRequestCount < limit)
		{
			const Int totalPlayingCount = totalCount - totalRequestCount;
			if (totalRequestCount + totalPlayingCount < limit)
			{
				event->setHandleToKill(0);
			}
			return FALSE;
		}
	}

	if (totalCount < limit)
	{
		event->setHandleToKill(0);
		return FALSE;
	}

	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Bool OpenALAudioManager::isPlayingLowerPriority(AudioEventRTS *event) const
{
	if (!event || !event->getAudioEventInfo())
	{
		return FALSE;
	}

	const AudioPriority priority = event->getAudioEventInfo()->m_priority;
	if (priority == AP_LOWEST)
	{
		return FALSE;
	}

	const auto &activeList = event->isPositionalAudio() ? m_playing3DSounds : m_playingSounds;
	for (const OpenALPlayingAudio *playing : activeList)
	{
		if (playing && playing->m_status != OAL_PS_Stopped &&
			playing->m_audioEventRTS && playing->m_audioEventRTS->getAudioEventInfo() &&
			playing->m_audioEventRTS->getAudioEventInfo()->m_priority < priority)
		{
			return TRUE;
		}
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
Bool OpenALAudioManager::isPlayingAlready(AudioEventRTS *event) const
{
	if (!event)
	{
		return FALSE;
	}

	const auto &activeList = event->isPositionalAudio() ? m_playing3DSounds : m_playingSounds;
	for (const OpenALPlayingAudio *playing : activeList)
	{
		if (playing && playing->m_status != OAL_PS_Stopped &&
			playing->m_audioEventRTS &&
			playing->m_audioEventRTS->getEventName() == event->getEventName())
		{
			return TRUE;
		}
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
Bool OpenALAudioManager::isObjectPlayingVoice(UnsignedInt objID) const
{
	if (objID == 0)
	{
		return FALSE;
	}

	auto checkList = [&](const std::list<OpenALPlayingAudio *> &list) -> Bool {
		for (const OpenALPlayingAudio *playing : list)
		{
			if (playing && playing->m_status != OAL_PS_Stopped &&
				playing->m_audioEventRTS && playing->m_audioEventRTS->getAudioEventInfo() &&
				static_cast<UnsignedInt>(playing->m_audioEventRTS->getObjectID()) == objID &&
				BitTest(playing->m_audioEventRTS->getAudioEventInfo()->m_type, ST_VOICE))
			{
				return TRUE;
			}
		}
		return FALSE;
	};

	return checkList(m_playingSounds) || checkList(m_playing3DSounds);
}

//-------------------------------------------------------------------------------------------------
void OpenALAudioManager::adjustVolumeOfPlayingAudio(AsciiString eventName, Real newVolume)
{
	auto updateList = [&](std::list<OpenALPlayingAudio *> &list) {
		for (OpenALPlayingAudio *playing : list)
		{
			if (playing && playing->m_audioEventRTS &&
				playing->m_audioEventRTS->getEventName() == eventName)
			{
				playing->m_audioEventRTS->setVolume(newVolume);
				adjustPlayingVolume(playing);
			}
		}
	};

	updateList(m_playingSounds);
	updateList(m_playing3DSounds);
	updateList(m_playingStreams);
}

//-------------------------------------------------------------------------------------------------
void OpenALAudioManager::removePlayingAudio(AsciiString eventName)
{
	auto removeFromList = [&](std::list<OpenALPlayingAudio *> &list) {
		for (auto it = list.begin(); it != list.end(); )
		{
			OpenALPlayingAudio *playing = *it;
			if (playing && playing->m_audioEventRTS &&
				playing->m_audioEventRTS->getEventName() == eventName)
			{
				releasePlayingAudio(playing);
				it = list.erase(it);
			}
			else
			{
				++it;
			}
		}
	};

	removeFromList(m_playingSounds);
	removeFromList(m_playing3DSounds);
	removeFromList(m_playingStreams);
}

//-------------------------------------------------------------------------------------------------
void OpenALAudioManager::removeAllDisabledAudio()
{
	auto removeFromList = [&](std::list<OpenALPlayingAudio *> &list) {
		for (auto it = list.begin(); it != list.end(); )
		{
			OpenALPlayingAudio *playing = *it;
			if (playing && playing->m_audioEventRTS &&
				playing->m_audioEventRTS->getVolume() == 0.0f)
			{
				releasePlayingAudio(playing);
				it = list.erase(it);
			}
			else
			{
				++it;
			}
		}
	};

	removeFromList(m_playingSounds);
	removeFromList(m_playing3DSounds);
	removeFromList(m_playingStreams);
}

//-------------------------------------------------------------------------------------------------
Bool OpenALAudioManager::has3DSensitiveStreamsPlaying(void) const
{
	for (const OpenALPlayingAudio *playing : m_playingStreams)
	{
		if (!playing || playing->m_status == OAL_PS_Stopped ||
			!playing->m_audioEventRTS || !playing->m_audioEventRTS->getAudioEventInfo())
		{
			continue;
		}
		if (playing->m_audioEventRTS->getAudioEventInfo()->m_soundType != AT_Music)
		{
			return TRUE;
		}
		if (!playing->m_audioEventRTS->getEventName().startsWith("Game_"))
		{
			return TRUE;
		}
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
void *OpenALAudioManager::getHandleForBink(void)
{
	// FFmpeg video backend handles video audio independently; return OpenAL device handle if needed.
	return m_alDevice;
}

//-------------------------------------------------------------------------------------------------
void OpenALAudioManager::releaseHandleForBink(void)
{
	// Nothing extra allocated for Bink on Linux.
}

//-------------------------------------------------------------------------------------------------
void OpenALAudioManager::friend_forcePlayAudioEventRTS(const AudioEventRTS *eventToPlay)
{
	if (!eventToPlay)
	{
		return;
	}

	if (!eventToPlay->getAudioEventInfo())
	{
		getInfoForAudioEvent(eventToPlay);
		if (!eventToPlay->getAudioEventInfo())
		{
			return;
		}
	}

	const AudioEventInfo *info = eventToPlay->getAudioEventInfo();
	switch (info->m_soundType)
	{
		case AT_Music:
			if (!isOn(AudioAffect_Music))
			{
				return;
			}
			break;
		case AT_SoundEffect:
			if (!isOn(AudioAffect_Sound) || !isOn(AudioAffect_Sound3D))
			{
				return;
			}
			break;
		case AT_Streaming:
			if (!isOn(AudioAffect_Speech))
			{
				return;
			}
			break;
	}

	AudioEventRTS *eventCopy = NEW AudioEventRTS(*eventToPlay);
	eventCopy->setPlayingHandle(allocateNewHandle());
	eventCopy->generateFilename();
	eventCopy->generatePlayInfo();

	for (const auto &adj : m_adjustedVolumes)
	{
		if (adj.first == eventCopy->getEventName())
		{
			eventCopy->setVolume(adj.second);
			break;
		}
	}

	OpenALPlayingAudio *audio = allocatePlayingAudio();
	audio->m_audioEventRTS = eventCopy;
	audio->m_type = OAL_PAT_Stream;
	audio->m_source = acquireSourceStream();
	if (audio->m_source == 0)
	{
		audio->m_source = acquireSource2D();
		audio->m_type = OAL_PAT_Sample;
	}

	if (audio->m_source != 0 && playStream(eventCopy, audio))
	{
		const Real gain = clampGain(eventCopy->getVolume() * getVolume(AudioAffect_Speech));
		if (!m_virtualMode)
		{
			alSourcef(static_cast<ALuint>(audio->m_source), AL_GAIN, gain);
		}
		m_forcePlayedAudio.push_back(audio);
	}
	else
	{
		releasePlayingAudio(audio);
	}
}

//-------------------------------------------------------------------------------------------------
void OpenALAudioManager::setListenerPosition(const Coord3D *newListenerPos, const Coord3D *newListenerOrientation)
{
	if (!newListenerPos || !newListenerOrientation)
	{
		return;
	}

	AudioManager::setListenerPosition(newListenerPos, newListenerOrientation);
	setDeviceListenerPosition();
}

//-------------------------------------------------------------------------------------------------
void OpenALAudioManager::setDeviceListenerPosition(void)
{
	if (m_virtualMode || !m_alContext)
	{
		return;
	}

	alListener3f(AL_POSITION, m_listenerPosition.x, m_listenerPosition.y, m_listenerPosition.z);

	Real fx = m_listenerOrientation.x;
	Real fy = m_listenerOrientation.y;
	Real fz = m_listenerOrientation.z;
	const Real lenSq = fx * fx + fy * fy + fz * fz;
	if (lenSq < 1e-6f)
	{
		fx = 0.0f;
		fy = 1.0f;
		fz = 0.0f;
	}
	else
	{
		const Real invLen = 1.0f / std::sqrt(lenSq);
		fx *= invLen;
		fy *= invLen;
		fz *= invLen;
	}

	// Generals uses right-handed world space with +X east, +Y north, +Z up.
	const ALfloat orientation[6] = { fx, fy, fz, 0.0f, 0.0f, 1.0f };
	alListenerfv(AL_ORIENTATION, orientation);
}

//-------------------------------------------------------------------------------------------------
void OpenALAudioManager::setHardwareAccelerated(Bool accel)
{
	AudioManager::setHardwareAccelerated(accel);
}

//-------------------------------------------------------------------------------------------------
void OpenALAudioManager::setSpeakerSurround(Bool surround)
{
	const Bool retEarly = (surround == m_surroundSpeakers);
	AudioManager::setSpeakerSurround(surround);
	if (retEarly)
	{
		return;
	}

	if (getAudioSettings())
	{
		const UnsignedInt speakerType = m_surroundSpeakers
			? getAudioSettings()->m_defaultSpeakerType3D
			: getAudioSettings()->m_defaultSpeakerType2D;
		setSpeakerType(speakerType);
	}
}

//-------------------------------------------------------------------------------------------------
Real OpenALAudioManager::getFileLengthMS(AsciiString strToLoad) const
{
	if (strToLoad.isEmpty())
	{
		return 0.0f;
	}

	Real cachedDuration = 0.0f;
	if (m_bufferCache && m_bufferCache->findDurationMS(strToLoad, cachedDuration))
	{
		return cachedDuration;
	}

	return OpenALAudioDecoder::probeDurationMS(strToLoad);
}

//-------------------------------------------------------------------------------------------------
void OpenALAudioManager::closeAnySamplesUsingFile(const void *fileToClose)
{
	if (!fileToClose)
	{
		return;
	}

	auto closeInList = [&](std::list<OpenALPlayingAudio *> &list) {
		for (auto it = list.begin(); it != list.end(); )
		{
			OpenALPlayingAudio *playing = *it;
			if (playing && playing->m_cachedBuffer == fileToClose)
			{
				// Detach cached buffer pointer so releasePlayingAudio does not re-enter mutex.
				playing->m_cachedBuffer = nullptr;
				releasePlayingAudio(playing);
				it = list.erase(it);
			}
			else
			{
				++it;
			}
		}
	};

	closeInList(m_playingSounds);
	closeInList(m_playing3DSounds);
}

//-------------------------------------------------------------------------------------------------
Bool OpenALAudioManager::shouldPlayLocally(const AudioEventRTS *audioEvent)
{
	if (!audioEvent || !audioEvent->getAudioEventInfo())
	{
		return FALSE;
	}

	if (!ThePlayerList || !ThePlayerList->getLocalPlayer())
	{
		return TRUE;
	}

	return AudioManager::shouldPlayLocally(audioEvent);
}

//-------------------------------------------------------------------------------------------------
void OpenALAudioManager::processRequestList(void)
{
	for (auto it = m_audioRequests.begin(); it != m_audioRequests.end(); )
	{
		AudioRequest *req = *it;
		if (!req)
		{
			it = m_audioRequests.erase(it);
			continue;
		}

		if (!shouldProcessRequestThisFrame(req))
		{
			adjustRequest(req);
			++it;
			continue;
		}

		if (!req->m_requiresCheckForSample || checkForSample(req))
		{
			processRequest(req);
		}
		else if (req->m_usePendingEvent && req->m_pendingEvent)
		{
			releaseAudioEventRTS(req->m_pendingEvent);
		}

		releaseAudioRequest(req);
		it = m_audioRequests.erase(it);
	}
}

//-------------------------------------------------------------------------------------------------
void OpenALAudioManager::processRequest(AudioRequest *req)
{
	switch (req->m_request)
	{
		case AR_Play:
			playAudioEvent(req->m_pendingEvent);
			break;
		case AR_Pause:
			pauseAudioEvent(req->m_handleToInteractOn);
			break;
		case AR_Stop:
			stopAudioEvent(req->m_handleToInteractOn);
			break;
	}
}

//-------------------------------------------------------------------------------------------------
Bool OpenALAudioManager::shouldProcessRequestThisFrame(AudioRequest *req) const
{
	if (!req->m_usePendingEvent || !req->m_pendingEvent)
	{
		return TRUE;
	}
	return req->m_pendingEvent->getDelay() < MSEC_PER_LOGICFRAME_REAL;
}

//-------------------------------------------------------------------------------------------------
void OpenALAudioManager::adjustRequest(AudioRequest *req)
{
	if (!req->m_usePendingEvent || !req->m_pendingEvent)
	{
		return;
	}
	req->m_pendingEvent->decrementDelay(MSEC_PER_LOGICFRAME_REAL);
	req->m_requiresCheckForSample = TRUE;
}

//-------------------------------------------------------------------------------------------------
Bool OpenALAudioManager::checkForSample(AudioRequest *req)
{
	if (!req->m_usePendingEvent || !req->m_pendingEvent)
	{
		return TRUE;
	}

	if (!req->m_pendingEvent->getAudioEventInfo())
	{
		getInfoForAudioEvent(req->m_pendingEvent);
	}

	const AudioEventInfo *info = req->m_pendingEvent->getAudioEventInfo();
	if (!info || info->m_soundType != AT_SoundEffect)
	{
		return TRUE;
	}

	return m_sound ? m_sound->canPlayNow(req->m_pendingEvent) : TRUE;
}

//-------------------------------------------------------------------------------------------------
void OpenALAudioManager::playAudioEvent(AudioEventRTS *event)
{
	if (!event)
	{
		return;
	}

	const AudioEventInfo *info = event->getAudioEventInfo();
	if (!info)
	{
		releaseAudioEventRTS(event);
		return;
	}

	const AudioHandle handleToKill = event->getHandleToKill();
	OpenALPlayingAudio *audio = allocatePlayingAudio();
	audio->m_audioEventRTS = event;

	auto replaceExisting = [&](std::list<OpenALPlayingAudio *> &list) -> Bool {
		if (!handleToKill)
		{
			return FALSE;
		}
		for (auto it = list.begin(); it != list.end(); ++it)
		{
			OpenALPlayingAudio *playing = *it;
			if (playing && playing->m_audioEventRTS &&
				playing->m_audioEventRTS->getPlayingHandle() == handleToKill)
			{
				releasePlayingAudio(playing);
				list.erase(it);
				return TRUE;
			}
		}
		return FALSE;
	};

	switch (info->m_soundType)
	{
		case AT_Music:
		case AT_Streaming:
		{
			if (info->m_soundType == AT_Streaming && event->getUninterruptable())
			{
				stopAllSpeech();
			}

			const Bool foundToReplace = replaceExisting(m_playingStreams);
			if (!handleToKill || foundToReplace)
			{
				audio->m_type = OAL_PAT_Stream;
				audio->m_source = acquireSourceStream();
				if (audio->m_source != 0 && playStream(event, audio))
				{
					if (info->m_soundType == AT_Streaming && event->getUninterruptable())
					{
						setDisallowSpeech(TRUE);
					}
					m_playingStreams.push_back(audio);
					audio = nullptr;
				}
			}
			break;
		}

		case AT_SoundEffect:
		{
			if (event->isPositionalAudio())
			{
				const Bool foundToReplace = replaceExisting(m_playing3DSounds);
				if (!handleToKill || foundToReplace)
				{
					UnsignedInt src = acquireSource3D();
					if (src == 0 && killLowestPrioritySoundImmediately(event))
					{
						src = acquireSource3D();
					}
					audio->m_type = OAL_PAT_3DSample;
					audio->m_source = src;
					if (src != 0 && playSample3D(event, audio))
					{
						if (m_sound)
						{
							m_sound->notifyOf3DSampleStart();
						}
						m_playing3DSounds.push_back(audio);
						audio = nullptr;
					}
				}
			}
			else
			{
				const Bool foundToReplace = replaceExisting(m_playingSounds);
				if (!handleToKill || foundToReplace)
				{
					UnsignedInt src = acquireSource2D();
					if (src == 0 && killLowestPrioritySoundImmediately(event))
					{
						src = acquireSource2D();
					}
					audio->m_type = OAL_PAT_Sample;
					audio->m_source = src;
					if (src != 0 && playSample2D(event, audio))
					{
						if (m_sound)
						{
							m_sound->notifyOf2DSampleStart();
						}
						m_playingSounds.push_back(audio);
						audio = nullptr;
					}
				}
			}
			break;
		}
	}

	if (audio)
	{
		releasePlayingAudio(audio);
	}
}

//-------------------------------------------------------------------------------------------------
void OpenALAudioManager::stopAudioEvent(AudioHandle handle)
{
	if (handle == AHSV_StopTheMusic || handle == AHSV_StopTheMusicFade)
	{
		for (auto it = m_playingStreams.begin(); it != m_playingStreams.end(); ++it)
		{
			OpenALPlayingAudio *audio = *it;
			if (audio && audio->m_audioEventRTS &&
				audio->m_audioEventRTS->getAudioEventInfo() &&
				audio->m_audioEventRTS->getAudioEventInfo()->m_soundType == AT_Music)
			{
				if (handle == AHSV_StopTheMusicFade)
				{
					audio->m_framesFaded = 0;
					m_fadingAudio.push_back(audio);
				}
				else
				{
					releasePlayingAudio(audio);
				}
				m_playingStreams.erase(it);
				return;
			}
		}
		return;
	}

	for (OpenALPlayingAudio *audio : m_playingStreams)
	{
		if (audio && audio->m_audioEventRTS && audio->m_audioEventRTS->getPlayingHandle() == handle)
		{
			audio->m_requestStop = TRUE;
			if (!m_virtualMode && audio->m_source != 0)
			{
				alSourceStop(static_cast<ALuint>(audio->m_source));
			}
			audio->m_status = OAL_PS_Stopped;
			return;
		}
	}

	for (OpenALPlayingAudio *audio : m_playingSounds)
	{
		if (audio && audio->m_audioEventRTS && audio->m_audioEventRTS->getPlayingHandle() == handle)
		{
			audio->m_requestStop = TRUE;
			if (!m_virtualMode && audio->m_source != 0)
			{
				alSourceStop(static_cast<ALuint>(audio->m_source));
			}
			audio->m_status = OAL_PS_Stopped;
			return;
		}
	}

	for (OpenALPlayingAudio *audio : m_playing3DSounds)
	{
		if (audio && audio->m_audioEventRTS && audio->m_audioEventRTS->getPlayingHandle() == handle)
		{
			audio->m_requestStop = TRUE;
			if (!m_virtualMode && audio->m_source != 0)
			{
				alSourceStop(static_cast<ALuint>(audio->m_source));
			}
			audio->m_status = OAL_PS_Stopped;
			return;
		}
	}
}

//-------------------------------------------------------------------------------------------------
void OpenALAudioManager::pauseAudioEvent(AudioHandle handle)
{
	auto pauseByHandle = [&](std::list<OpenALPlayingAudio *> &list) -> Bool {
		for (OpenALPlayingAudio *audio : list)
		{
			if (audio && audio->m_audioEventRTS && audio->m_audioEventRTS->getPlayingHandle() == handle)
			{
				if (audio->m_status == OAL_PS_Playing)
				{
					if (!m_virtualMode && audio->m_source != 0)
					{
						alSourcePause(static_cast<ALuint>(audio->m_source));
					}
					audio->m_status = OAL_PS_Paused;
				}
				return TRUE;
			}
		}
		return FALSE;
	};

	if (pauseByHandle(m_playingSounds))
	{
		return;
	}
	if (pauseByHandle(m_playing3DSounds))
	{
		return;
	}
	pauseByHandle(m_playingStreams);
}

//-------------------------------------------------------------------------------------------------
Bool OpenALAudioManager::playSample2D(AudioEventRTS *event, OpenALPlayingAudio *audio)
{
	if (!event || !audio || !m_bufferCache)
	{
		return FALSE;
	}

	OpenALCachedBuffer *cached = m_bufferCache->acquireBuffer(event, FALSE);
	if (!cached)
	{
		return FALSE;
	}

	audio->m_cachedBuffer = cached;
	audio->m_durationMS = cached->m_durationMS;
	audio->m_elapsedMS = 0.0f;
	audio->m_status = OAL_PS_Playing;
	audio->m_lastTick = std::chrono::steady_clock::now();

	if (!m_virtualMode && audio->m_source != 0)
	{
		const ALuint src = static_cast<ALuint>(audio->m_source);
		alSourceStop(src);
		alSourcei(src, AL_BUFFER, static_cast<ALint>(cached->m_alBuffer));
		alSourcei(src, AL_SOURCE_RELATIVE, AL_TRUE);
		alSource3f(src, AL_POSITION, 0.0f, 0.0f, 0.0f);
		alSourcef(src, AL_ROLLOFF_FACTOR, 0.0f);
		alSourcei(src, AL_LOOPING, AL_FALSE);
		alSourcef(src, AL_PITCH, clampPitch(event->getPitchShift()));
		adjustPlayingVolume(audio);
		alSourcePlay(src);
	}

	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Bool OpenALAudioManager::playSample3D(AudioEventRTS *event, OpenALPlayingAudio *audio)
{
	if (!event || !audio || !m_bufferCache)
	{
		return FALSE;
	}

	const Coord3D *pos = event->getCurrentPosition();
	if (!pos)
	{
		return FALSE;
	}

	// OpenAL spatializes mono buffers only; downmix stereo 3D SFX to mono.
	OpenALCachedBuffer *cached = m_bufferCache->acquireBuffer(event, TRUE);
	if (!cached)
	{
		return FALSE;
	}

	audio->m_cachedBuffer = cached;
	audio->m_durationMS = cached->m_durationMS;
	audio->m_elapsedMS = 0.0f;
	audio->m_status = OAL_PS_Playing;
	audio->m_lastTick = std::chrono::steady_clock::now();

	if (!m_virtualMode && audio->m_source != 0)
	{
		const ALuint src = static_cast<ALuint>(audio->m_source);
		const AudioEventInfo *info = event->getAudioEventInfo();
		Real minDist = kDefaultMinRange;
		Real maxDist = kDefaultMaxRange;
		if (info)
		{
			if (BitTest(info->m_type, ST_GLOBAL) && getAudioSettings())
			{
				minDist = static_cast<Real>(getAudioSettings()->m_globalMinRange);
				maxDist = static_cast<Real>(getAudioSettings()->m_globalMaxRange);
			}
			else
			{
				minDist = info->m_minDistance;
				maxDist = info->m_maxDistance;
			}
		}
		if (minDist <= 0.0f)
		{
			minDist = 1.0f;
		}
		if (maxDist < minDist)
		{
			maxDist = minDist;
		}

		alSourceStop(src);
		alSourcei(src, AL_BUFFER, static_cast<ALint>(cached->m_alBuffer));
		alSourcei(src, AL_SOURCE_RELATIVE, AL_FALSE);
		alSource3f(src, AL_POSITION, pos->x, pos->y, pos->z);
		alSourcef(src, AL_REFERENCE_DISTANCE, minDist);
		alSourcef(src, AL_MAX_DISTANCE, maxDist);
		alSourcef(src, AL_ROLLOFF_FACTOR, 1.0f);
		alSourcei(src, AL_LOOPING, AL_FALSE);
		alSourcef(src, AL_PITCH, clampPitch(event->getPitchShift()));
		adjustPlayingVolume(audio);
		alSourcePlay(src);
	}

	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Bool OpenALAudioManager::playStream(AudioEventRTS *event, OpenALPlayingAudio *audio)
{
	if (!event || !audio)
	{
		return FALSE;
	}

	const AsciiString filename = event->getFilename();
	if (filename.isEmpty())
	{
		return FALSE;
	}

	DecodedAudioData decoded;
	if (!OpenALAudioDecoder::decodeFromPath(filename, decoded, FALSE) || !decoded.isValid())
	{
		return FALSE;
	}

	audio->m_durationMS = decoded.durationMS;
	audio->m_elapsedMS = 0.0f;
	audio->m_status = OAL_PS_Playing;
	audio->m_lastTick = std::chrono::steady_clock::now();

	if (!m_virtualMode && audio->m_source != 0)
	{
		ALuint alBuf = 0;
		alGetError();
		alGenBuffers(1, &alBuf);
		if (alGetError() != AL_NO_ERROR || alBuf == 0)
		{
			return FALSE;
		}

		const ALenum format = (decoded.channels == 1) ? AL_FORMAT_MONO16 : AL_FORMAT_STEREO16;
		alBufferData(
			alBuf,
			format,
			decoded.samples.data(),
			static_cast<ALsizei>(decoded.byteSize()),
			static_cast<ALsizei>(decoded.sampleRate));

		if (alGetError() != AL_NO_ERROR)
		{
			alDeleteBuffers(1, &alBuf);
			return FALSE;
		}

		audio->m_streamBuffer = static_cast<UnsignedInt>(alBuf);

		const ALuint src = static_cast<ALuint>(audio->m_source);
		alSourceStop(src);
		alSourcei(src, AL_BUFFER, static_cast<ALint>(alBuf));
		alSourcei(src, AL_SOURCE_RELATIVE, AL_TRUE);
		alSource3f(src, AL_POSITION, 0.0f, 0.0f, 0.0f);
		alSourcef(src, AL_ROLLOFF_FACTOR, 0.0f);
		// Music loops are driven in notifyOfAudioCompletion() so m_completedLoops stays accurate.
		alSourcei(src, AL_LOOPING, AL_FALSE);
		alSourcef(src, AL_PITCH, 1.0f);
		adjustPlayingVolume(audio);
		alSourcePlay(src);
	}

	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Bool OpenALAudioManager::startNextLoop(OpenALPlayingAudio *looping)
{
	if (!looping || !looping->m_audioEventRTS)
	{
		return FALSE;
	}

	if (m_bufferCache && looping->m_cachedBuffer)
	{
		m_bufferCache->releaseBuffer(looping->m_cachedBuffer);
		looping->m_cachedBuffer = nullptr;
	}

	if (looping->m_requestStop)
	{
		return FALSE;
	}

	if (looping->m_audioEventRTS->hasMoreLoops())
	{
		looping->m_audioEventRTS->generateFilename();

		if (looping->m_audioEventRTS->getDelay() > MSEC_PER_LOGICFRAME_REAL)
		{
			looping->m_cleanupAudioEventRTS = FALSE;
			looping->m_requestStop = TRUE;
			looping->m_status = OAL_PS_Stopped;

			AudioRequest *req = allocateAudioRequest(TRUE);
			req->m_pendingEvent = looping->m_audioEventRTS;
			req->m_request = AR_Play;
			req->m_requiresCheckForSample = TRUE;
			appendAudioRequest(req);
			return TRUE;
		}

		if (looping->m_type == OAL_PAT_3DSample)
		{
			return playSample3D(looping->m_audioEventRTS, looping);
		}
		return playSample2D(looping->m_audioEventRTS, looping);
	}

	return FALSE;
}

//-------------------------------------------------------------------------------------------------
void OpenALAudioManager::processPlayingList()
{
	const auto now = std::chrono::steady_clock::now();

	auto pollSourceFinished = [&](OpenALPlayingAudio *playing) -> Bool {
		if (!playing || playing->m_status != OAL_PS_Playing)
		{
			return FALSE;
		}
		if (!m_virtualMode && playing->m_source != 0)
		{
			ALint state = AL_STOPPED;
			alGetSourcei(static_cast<ALuint>(playing->m_source), AL_SOURCE_STATE, &state);
			return (state == AL_STOPPED) ? TRUE : FALSE;
		}

		// Virtual software mode: advance elapsed time against decoded duration.
		const auto deltaMS = std::chrono::duration<Real, std::milli>(now - playing->m_lastTick).count();
		playing->m_lastTick = now;
		playing->m_elapsedMS += deltaMS;
		return (playing->m_durationMS > 0.0f && playing->m_elapsedMS >= playing->m_durationMS) ? TRUE : FALSE;
	};

	// 2D sounds
	for (auto it = m_playingSounds.begin(); it != m_playingSounds.end(); )
	{
		OpenALPlayingAudio *playing = *it;
		if (!playing)
		{
			it = m_playingSounds.erase(it);
			continue;
		}

		if (pollSourceFinished(playing))
		{
			notifyOfAudioCompletion(playing->m_source, OAL_PAT_Sample);
		}

		if (playing->m_status == OAL_PS_Stopped)
		{
			releasePlayingAudio(playing);
			it = m_playingSounds.erase(it);
		}
		else
		{
			if (m_volumeHasChanged)
			{
				adjustPlayingVolume(playing);
			}
			++it;
		}
	}

	// 3D positional sounds
	for (auto it = m_playing3DSounds.begin(); it != m_playing3DSounds.end(); )
	{
		OpenALPlayingAudio *playing = *it;
		if (!playing)
		{
			it = m_playing3DSounds.erase(it);
			continue;
		}

		if (pollSourceFinished(playing))
		{
			notifyOfAudioCompletion(playing->m_source, OAL_PAT_3DSample);
		}

		if (playing->m_status == OAL_PS_Stopped)
		{
			releasePlayingAudio(playing);
			it = m_playing3DSounds.erase(it);
			continue;
		}

		if (m_volumeHasChanged)
		{
			adjustPlayingVolume(playing);
		}

		const Coord3D *pos = playing->m_audioEventRTS ? playing->m_audioEventRTS->getCurrentPosition() : nullptr;
		if (!pos)
		{
			releasePlayingAudio(playing);
			it = m_playing3DSounds.erase(it);
			continue;
		}

		if (playing->m_audioEventRTS->isDead())
		{
			stopAudioEvent(playing->m_audioEventRTS->getPlayingHandle());
			++it;
			continue;
		}

		const AudioEventInfo *info = playing->m_audioEventRTS->getAudioEventInfo();
		const Bool playAnyways = info && (BitTest(info->m_type, ST_GLOBAL) || info->m_priority == AP_CRITICAL);
		Real volForConsideration = getEffectiveVolume(playing->m_audioEventRTS);
		if (m_sound3DVolume > 0.0f)
		{
			volForConsideration /= m_sound3DVolume;
		}
		const Real minVol = getAudioSettings() ? getAudioSettings()->m_minVolume : 0.01f;
		if (volForConsideration < minVol && !playAnyways)
		{
			releasePlayingAudio(playing);
			it = m_playing3DSounds.erase(it);
			continue;
		}

		if (!m_virtualMode && playing->m_source != 0)
		{
			alSource3f(static_cast<ALuint>(playing->m_source), AL_POSITION, pos->x, pos->y, pos->z);
		}
		++it;
	}

	// Streams (Music + Speech)
	for (auto it = m_playingStreams.begin(); it != m_playingStreams.end(); )
	{
		OpenALPlayingAudio *playing = *it;
		if (!playing)
		{
			it = m_playingStreams.erase(it);
			continue;
		}

		if (pollSourceFinished(playing))
		{
			notifyOfAudioCompletion(playing->m_source, OAL_PAT_Stream);
		}

		if (playing->m_status == OAL_PS_Stopped)
		{
			releasePlayingAudio(playing);
			it = m_playingStreams.erase(it);
		}
		else
		{
			if (m_volumeHasChanged)
			{
				adjustPlayingVolume(playing);
			}
			++it;
		}
	}

	// Force-played briefing audio
	for (auto it = m_forcePlayedAudio.begin(); it != m_forcePlayedAudio.end(); )
	{
		OpenALPlayingAudio *playing = *it;
		if (!playing)
		{
			it = m_forcePlayedAudio.erase(it);
			continue;
		}
		if (pollSourceFinished(playing) || playing->m_status == OAL_PS_Stopped)
		{
			releasePlayingAudio(playing);
			it = m_forcePlayedAudio.erase(it);
		}
		else
		{
			++it;
		}
	}

	if (m_volumeHasChanged)
	{
		m_volumeHasChanged = FALSE;
	}
}

//-------------------------------------------------------------------------------------------------
void OpenALAudioManager::processFadingList()
{
	const Int fadeFrames = (getAudioSettings() && getAudioSettings()->m_fadeAudioFrames > 0)
		? getAudioSettings()->m_fadeAudioFrames
		: kDefaultFadeFrames;

	for (auto it = m_fadingAudio.begin(); it != m_fadingAudio.end(); )
	{
		OpenALPlayingAudio *playing = *it;
		if (!playing)
		{
			it = m_fadingAudio.erase(it);
			continue;
		}

		if (playing->m_framesFaded >= fadeFrames)
		{
			playing->m_status = OAL_PS_Stopped;
			playing->m_requestStop = TRUE;
			releasePlayingAudio(playing);
			it = m_fadingAudio.erase(it);
			continue;
		}

		++playing->m_framesFaded;
		Real gain = getEffectiveVolume(playing->m_audioEventRTS);
		gain *= (1.0f - static_cast<Real>(playing->m_framesFaded) / static_cast<Real>(fadeFrames));

		if (!m_virtualMode && playing->m_source != 0)
		{
			alSourcef(static_cast<ALuint>(playing->m_source), AL_GAIN, clampGain(gain));
		}

		++it;
	}
}

//-------------------------------------------------------------------------------------------------
void OpenALAudioManager::processStoppedList()
{
	for (auto it = m_stoppedAudio.begin(); it != m_stoppedAudio.end(); )
	{
		OpenALPlayingAudio *playing = *it;
		if (playing)
		{
			releasePlayingAudio(playing);
		}
		it = m_stoppedAudio.erase(it);
	}
}

//-------------------------------------------------------------------------------------------------
UnsignedInt OpenALAudioManager::acquireSource2D()
{
	if (m_available2DSources.empty())
	{
		return 0;
	}
	const UnsignedInt src = m_available2DSources.front();
	m_available2DSources.pop_front();
	return src;
}

//-------------------------------------------------------------------------------------------------
UnsignedInt OpenALAudioManager::acquireSource3D()
{
	if (m_available3DSources.empty())
	{
		return 0;
	}
	const UnsignedInt src = m_available3DSources.front();
	m_available3DSources.pop_front();
	return src;
}

//-------------------------------------------------------------------------------------------------
UnsignedInt OpenALAudioManager::acquireSourceStream()
{
	if (m_availableStreamSources.empty())
	{
		return 0;
	}
	const UnsignedInt src = m_availableStreamSources.front();
	m_availableStreamSources.pop_front();
	return src;
}

//-------------------------------------------------------------------------------------------------
void OpenALAudioManager::recycleSource(OpenALPlayingAudio *audio)
{
	if (!audio)
	{
		return;
	}

	if (!m_virtualMode && audio->m_source != 0)
	{
		const ALuint src = static_cast<ALuint>(audio->m_source);
		alSourceStop(src);
		alSourcei(src, AL_BUFFER, 0);
	}

	if (!m_virtualMode && audio->m_streamBuffer != 0)
	{
		ALuint buf = static_cast<ALuint>(audio->m_streamBuffer);
		alDeleteBuffers(1, &buf);
		audio->m_streamBuffer = 0;
	}

	if (audio->m_source != 0)
	{
		switch (audio->m_type)
		{
			case OAL_PAT_Sample:
				m_available2DSources.push_back(audio->m_source);
				break;
			case OAL_PAT_3DSample:
				m_available3DSources.push_back(audio->m_source);
				break;
			case OAL_PAT_Stream:
				m_availableStreamSources.push_back(audio->m_source);
				break;
			default:
				break;
		}
		audio->m_source = 0;
	}
	audio->m_type = OAL_PAT_INVALID;
}

//-------------------------------------------------------------------------------------------------
OpenALPlayingAudio *OpenALAudioManager::allocatePlayingAudio()
{
	auto *aud = NEW OpenALPlayingAudio;
	aud->m_status = OAL_PS_Playing;
	aud->m_lastTick = std::chrono::steady_clock::now();
	return aud;
}

//-------------------------------------------------------------------------------------------------
void OpenALAudioManager::releasePlayingAudio(OpenALPlayingAudio *release)
{
	if (!release)
	{
		return;
	}

	if (release->m_audioEventRTS && release->m_audioEventRTS->getAudioEventInfo())
	{
		const AudioEventInfo *info = release->m_audioEventRTS->getAudioEventInfo();
		if (info->m_soundType == AT_SoundEffect && m_sound && release->m_source != 0 && release->m_cachedBuffer != nullptr)
		{
			if (release->m_type == OAL_PAT_Sample)
			{
				m_sound->notifyOf2DSampleCompletion();
			}
			else if (release->m_type == OAL_PAT_3DSample)
			{
				m_sound->notifyOf3DSampleCompletion();
			}
		}
		if (info->m_soundType == AT_Streaming && release->m_audioEventRTS->getUninterruptable())
		{
			setDisallowSpeech(FALSE);
		}
	}

	recycleSource(release);

	if (m_bufferCache && release->m_cachedBuffer)
	{
		m_bufferCache->releaseBuffer(release->m_cachedBuffer);
		release->m_cachedBuffer = nullptr;
	}

	if (release->m_cleanupAudioEventRTS && release->m_audioEventRTS)
	{
		releaseAudioEventRTS(release->m_audioEventRTS);
		release->m_audioEventRTS = nullptr;
	}

	delete release;
}

//-------------------------------------------------------------------------------------------------
OpenALPlayingAudio *OpenALAudioManager::findPlayingAudioFrom(UnsignedInt sourceHandle, UnsignedInt flags)
{
	auto search = [&](std::list<OpenALPlayingAudio *> &list) -> OpenALPlayingAudio * {
		for (OpenALPlayingAudio *playing : list)
		{
			if (playing && playing->m_source == sourceHandle)
			{
				return playing;
			}
		}
		return nullptr;
	};

	if (flags == OAL_PAT_Sample)
	{
		return search(m_playingSounds);
	}
	if (flags == OAL_PAT_3DSample)
	{
		return search(m_playing3DSounds);
	}
	if (flags == OAL_PAT_Stream)
	{
		return search(m_playingStreams);
	}
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
AudioEventRTS *OpenALAudioManager::findLowestPrioritySound(AudioEventRTS *event)
{
	if (!event || !event->getAudioEventInfo())
	{
		return nullptr;
	}

	const AudioPriority priority = event->getAudioEventInfo()->m_priority;
	if (priority == AP_LOWEST)
	{
		return nullptr;
	}

	AudioEventRTS *lowestPriorityEvent = nullptr;
	AudioPriority lowestPriority = priority;

	const auto &activeList = event->isPositionalAudio() ? m_playing3DSounds : m_playingSounds;
	for (const OpenALPlayingAudio *playing : activeList)
	{
		if (!playing || !playing->m_audioEventRTS || !playing->m_audioEventRTS->getAudioEventInfo())
		{
			continue;
		}
		const AudioPriority itPriority = playing->m_audioEventRTS->getAudioEventInfo()->m_priority;
		if (itPriority < priority)
		{
			if (!lowestPriorityEvent || itPriority < lowestPriority)
			{
				lowestPriorityEvent = playing->m_audioEventRTS;
				lowestPriority = itPriority;
				if (lowestPriority == AP_LOWEST)
				{
					return lowestPriorityEvent;
				}
			}
		}
	}

	return lowestPriorityEvent;
}

//-------------------------------------------------------------------------------------------------
Bool OpenALAudioManager::killLowestPrioritySoundImmediately(AudioEventRTS *event)
{
	AudioEventRTS *lowest = findLowestPrioritySound(event);
	if (!lowest)
	{
		return FALSE;
	}

	auto &activeList = event->isPositionalAudio() ? m_playing3DSounds : m_playingSounds;
	for (auto it = activeList.begin(); it != activeList.end(); ++it)
	{
		OpenALPlayingAudio *playing = *it;
		if (playing && playing->m_audioEventRTS == lowest)
		{
			releasePlayingAudio(playing);
			activeList.erase(it);
			return TRUE;
		}
	}

	return FALSE;
}

//-------------------------------------------------------------------------------------------------
void OpenALAudioManager::stopAllAudioImmediately()
{
	auto clearList = [&](std::list<OpenALPlayingAudio *> &list) {
		for (auto it = list.begin(); it != list.end(); )
		{
			OpenALPlayingAudio *playing = *it;
			if (playing)
			{
				releasePlayingAudio(playing);
			}
			it = list.erase(it);
		}
	};

	clearList(m_playingSounds);
	clearList(m_playing3DSounds);
	clearList(m_playingStreams);
	clearList(m_fadingAudio);
	clearList(m_stoppedAudio);
	clearList(m_forcePlayedAudio);
}

//-------------------------------------------------------------------------------------------------
void OpenALAudioManager::stopAllSpeech()
{
	for (auto it = m_playingStreams.begin(); it != m_playingStreams.end(); )
	{
		OpenALPlayingAudio *playing = *it;
		if (playing && playing->m_audioEventRTS &&
			playing->m_audioEventRTS->getAudioEventInfo() &&
			playing->m_audioEventRTS->getAudioEventInfo()->m_soundType == AT_Streaming)
		{
			releasePlayingAudio(playing);
			it = m_playingStreams.erase(it);
		}
		else
		{
			++it;
		}
	}
}

//-------------------------------------------------------------------------------------------------
Real OpenALAudioManager::getCategoryVolume(const AudioEventRTS *event) const
{
	if (!event || !event->getAudioEventInfo())
	{
		return m_soundVolume;
	}

	const AudioType st = event->getAudioEventInfo()->m_soundType;
	if (st == AT_Music)
	{
		return m_musicVolume;
	}
	if (st == AT_Streaming)
	{
		return m_speechVolume;
	}
	return event->isPositionalAudio() ? m_sound3DVolume : m_soundVolume;
}

//-------------------------------------------------------------------------------------------------
void OpenALAudioManager::adjustPlayingVolume(OpenALPlayingAudio *audio)
{
	if (!audio || !audio->m_audioEventRTS || m_virtualMode || audio->m_source == 0)
	{
		return;
	}

	Real volumeShift = audio->m_audioEventRTS->getVolumeShift();
	if (volumeShift <= 0.0f)
	{
		volumeShift = 1.0f;
	}

	const Real desiredVolume = audio->m_audioEventRTS->getVolume() * volumeShift * getCategoryVolume(audio->m_audioEventRTS);
	alSourcef(static_cast<ALuint>(audio->m_source), AL_GAIN, clampGain(desiredVolume));
}

//-------------------------------------------------------------------------------------------------
void OpenALAudioManager::applyAllPlayingVolumes()
{
	for (OpenALPlayingAudio *playing : m_playingSounds)
	{
		adjustPlayingVolume(playing);
	}
	for (OpenALPlayingAudio *playing : m_playing3DSounds)
	{
		adjustPlayingVolume(playing);
	}
	for (OpenALPlayingAudio *playing : m_playingStreams)
	{
		adjustPlayingVolume(playing);
	}
}

//-------------------------------------------------------------------------------------------------
Real OpenALAudioManager::getEffectiveVolume(AudioEventRTS *event) const
{
	if (!event || !event->getAudioEventInfo())
	{
		return 0.0f;
	}

	Real volumeShift = event->getVolumeShift();
	if (volumeShift <= 0.0f)
	{
		volumeShift = 1.0f;
	}

	Real volume = event->getVolume() * volumeShift * getCategoryVolume(event);
	const AudioEventInfo *info = event->getAudioEventInfo();
	if (info->m_soundType == AT_SoundEffect && event->isPositionalAudio())
	{
		const Coord3D *pos = event->getCurrentPosition();
		if (pos)
		{
			Coord3D delta = m_listenerPosition;
			delta.sub(pos);
			Real minDist = info->m_minDistance;
			Real maxDist = info->m_maxDistance;
			if (BitTest(info->m_type, ST_GLOBAL) && getAudioSettings())
			{
				minDist = static_cast<Real>(getAudioSettings()->m_globalMinRange);
				maxDist = static_cast<Real>(getAudioSettings()->m_globalMaxRange);
			}
			const Real dist = delta.length();
			if (maxDist > 0.0f && dist >= maxDist)
			{
				volume = 0.0f;
			}
			else if (minDist > 0.0f && dist > minDist)
			{
				volume *= (minDist / dist);
			}
		}
	}

	return clampGain(volume);
}

//-------------------------------------------------------------------------------------------------
AudioManager *CreateOpenALAudioManager()
{
	return NEW OpenALAudioManager;
}

// Base Generals has no level-specific audio definitions; only pending requests
// need to be released when resetting or shutting down the backend.
void OpenALAudioManager::removeAllAudioRequests()
{
    for (AudioRequest *request : m_audioRequests)
        releaseAudioRequest(request);
    m_audioRequests.clear();
}

// Match the base game's Miles backend: these legacy hooks have no behavior.
void OpenALAudioManager::stopAllAmbientsBy(Object *) {}
void OpenALAudioManager::stopAllAmbientsBy(Drawable *) {}
