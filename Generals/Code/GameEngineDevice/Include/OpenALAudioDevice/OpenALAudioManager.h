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

// FILE: OpenALAudioManager.h /////////////////////////////////////////////////////////////////////
// OpenAL Soft + FFmpeg implementation of AudioManager for Linux Native port.
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#ifndef _OPENAL_AUDIO_MANAGER_H_
#define _OPENAL_AUDIO_MANAGER_H_

#include "Common/AsciiString.h"
#include "Common/GameAudio.h"

#include <chrono>
#include <cstdint>
#include <list>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

class AudioEventRTS;
struct AudioEventInfo;
struct AudioRequest;

enum OpenALPlayingType
{
	OAL_PAT_Sample = 0,
	OAL_PAT_3DSample,
	OAL_PAT_Stream,
	OAL_PAT_INVALID
};

enum OpenALPlayingStatus
{
	OAL_PS_Playing = 0,
	OAL_PS_Stopped,
	OAL_PS_Paused
};

struct OpenALCachedBuffer
{
	UnsignedInt m_alBuffer = 0;
	UnsignedInt m_byteSize = 0;
	Real m_durationMS = 0.0f;
	Int m_sampleRate = 0;
	Int m_channels = 0;
	UnsignedInt m_openCount = 0;
	uint64_t m_lastAccessSeq = 0;
	const AudioEventInfo *m_eventInfo = nullptr;
};

struct OpenALPlayingAudio
{
	UnsignedInt m_source = 0;
	UnsignedInt m_streamBuffer = 0; // Dedicated OpenAL buffer for streams (AT_Music / AT_Streaming)
	OpenALPlayingType m_type = OAL_PAT_INVALID;
	OpenALPlayingStatus m_status = OAL_PS_Playing;
	AudioEventRTS *m_audioEventRTS = nullptr;
	OpenALCachedBuffer *m_cachedBuffer = nullptr;
	Bool m_requestStop = FALSE;
	Bool m_cleanupAudioEventRTS = TRUE;
	Int m_framesFaded = 0;
	Int m_completedLoops = 0;
	Real m_durationMS = 0.0f;
	Real m_elapsedMS = 0.0f;
	std::chrono::steady_clock::time_point m_lastTick{};
};

class OpenALBufferCache
{
public:
	OpenALBufferCache();
	~OpenALBufferCache();

	void setMaxSize(UnsignedInt size);
	void setVirtualMode(Bool isVirtual);
	void setOwner(class OpenALAudioManager *owner);

	OpenALCachedBuffer *acquireBuffer(AudioEventRTS *event, Bool forceMono);
	void releaseBuffer(OpenALCachedBuffer *buffer);
	void clearAll();

	Bool findDurationMS(const AsciiString &filename, Real &outDurationMS) const;

	UnsignedInt getCurrentlyUsedSize() const { return m_currentlyUsedSize; }
	UnsignedInt getMaxSize() const { return m_maxSize; }

private:
	void destroyEntry(OpenALCachedBuffer &entry);
	Bool freeEnoughSpace(UnsignedInt bytesNeeded, const AudioEventInfo *incomingInfo);

	std::unordered_map<std::string, OpenALCachedBuffer> m_entries;
	UnsignedInt m_currentlyUsedSize = 0;
	UnsignedInt m_maxSize = 16u * 1024u * 1024u;
	uint64_t m_accessCounter = 0;
	Bool m_virtualMode = FALSE;
	class OpenALAudioManager *m_owner = nullptr;
	mutable std::mutex m_mutex;
};

class OpenALAudioManager : public AudioManager
{
public:
	OpenALAudioManager();
	virtual ~OpenALAudioManager();

#if defined(_DEBUG) || defined(_INTERNAL)
	virtual void audioDebugDisplay(DebugDisplayInterface *dd, void *userData, FILE *fp = NULL) override;
#endif

	// From SubsystemInterface / AudioManager
	virtual void init() override;
	virtual void postProcessLoad() override;
	virtual void reset() override;
	virtual void update() override;

	// Focus handling
	virtual void loseFocus(void) override;
	virtual void regainFocus(void) override;

	// Playback controls
	virtual void stopAudio(AudioAffect which) override;
	virtual void pauseAudio(AudioAffect which) override;
	virtual void resumeAudio(AudioAffect which) override;
	virtual void pauseAmbient(Bool shouldPause) override;
	virtual void killAudioEventImmediately(AudioHandle audioEvent) override;

	virtual void stopAllAmbientsBy(Object *obj) override;
	virtual void stopAllAmbientsBy(Drawable *draw) override;

	// Music controls
	virtual void nextMusicTrack(void) override;
	virtual void prevMusicTrack(void) override;
	virtual Bool isMusicPlaying(void) const override;
	virtual Bool hasMusicTrackCompleted(const AsciiString &trackName, Int numberOfTimes) const override;
	virtual AsciiString getMusicTrackName(void) const override;

	// Playing queries
	virtual Bool isCurrentlyPlaying(AudioHandle handle) override;
	Bool has3DSound(AudioHandle handle) const;

	// Device lifecycle
	virtual void openDevice(void) override;
	virtual void closeDevice(void) override;
	virtual void *getDevice(void) override { return m_alDevice; }
	Bool isVirtualMode(void) const { return m_virtualMode; }
	void setForceVirtualMode(Bool forceVirtual) { m_forceVirtualMode = forceVirtual; }

	// Completion notifications
	virtual void notifyOfAudioCompletion(UnsignedInt audioCompleted, UnsignedInt flags) override;

	// Provider / speaker enumeration
	virtual UnsignedInt getProviderCount(void) const override;
	virtual AsciiString getProviderName(UnsignedInt providerNum) const override;
	virtual UnsignedInt getProviderIndex(AsciiString providerName) const override;
	virtual void selectProvider(UnsignedInt providerNdx) override;
	virtual void unselectProvider(void) override;
	virtual UnsignedInt getSelectedProvider(void) const override;
	virtual void setSpeakerType(UnsignedInt speakerType) override;
	virtual UnsignedInt getSpeakerType(void) override;

	// Channel counts
	virtual UnsignedInt getNum2DSamples(void) const override;
	virtual UnsignedInt getNum3DSamples(void) const override;
	virtual UnsignedInt getNumStreams(void) const override;

	// Prioritization & limits
	virtual Bool doesViolateLimit(AudioEventRTS *event) const override;
	virtual Bool isPlayingLowerPriority(AudioEventRTS *event) const override;
	virtual Bool isPlayingAlready(AudioEventRTS *event) const override;
	virtual Bool isObjectPlayingVoice(UnsignedInt objID) const override;

	virtual void adjustVolumeOfPlayingAudio(AsciiString eventName, Real newVolume) override;
	virtual void removePlayingAudio(AsciiString eventName) override;
	virtual void removeAllDisabledAudio() override;

	Bool has3DSensitiveStreamsPlaying(void) const;

	virtual void *getHandleForBink(void) override;
	virtual void releaseHandleForBink(void) override;

	virtual void friend_forcePlayAudioEventRTS(const AudioEventRTS *eventToPlay) override;

	virtual void setListenerPosition(const Coord3D *newListenerPos, const Coord3D *newListenerOrientation) override;

	virtual void processRequestList(void) override;

	virtual void setHardwareAccelerated(Bool accel) override;
	virtual void setSpeakerSurround(Bool surround) override;

	virtual void setPreferredProvider(AsciiString providerNdx) override { m_pref3DProvider = providerNdx; }
	virtual void setPreferredSpeaker(AsciiString speakerType) override { m_prefSpeaker = speakerType; }

	virtual Real getFileLengthMS(AsciiString strToLoad) const override;
	virtual void closeAnySamplesUsingFile(const void *fileToClose) override;

	// Diagnostics / testing helpers
	UnsignedInt getActive2DSoundCount() const { return static_cast<UnsignedInt>(m_playingSounds.size()); }
	UnsignedInt getActive3DSoundCount() const { return static_cast<UnsignedInt>(m_playing3DSounds.size()); }
	UnsignedInt getActiveStreamCount() const { return static_cast<UnsignedInt>(m_playingStreams.size()); }

protected:
	virtual Bool shouldPlayLocally(const AudioEventRTS *audioEvent) override;
	virtual void setDeviceListenerPosition(void) override;

private:
	void removeAllAudioRequests();
	void initDefaultAudioSettings();
	void buildProviderList();
	void initSourcePools();
	void freeAllSources();
	void stopAllAudioImmediately();
	void stopAllSpeech();

	void processRequest(AudioRequest *req);
	void processPlayingList();
	void processFadingList();
	void processStoppedList();

	Bool shouldProcessRequestThisFrame(AudioRequest *req) const;
	void adjustRequest(AudioRequest *req);
	Bool checkForSample(AudioRequest *req);

	void playAudioEvent(AudioEventRTS *event);
	void stopAudioEvent(AudioHandle handle);
	void pauseAudioEvent(AudioHandle handle);

	Bool playSample2D(AudioEventRTS *event, OpenALPlayingAudio *audio);
	Bool playSample3D(AudioEventRTS *event, OpenALPlayingAudio *audio);
	Bool playStream(AudioEventRTS *event, OpenALPlayingAudio *audio);
	Bool startNextLoop(OpenALPlayingAudio *looping);

	UnsignedInt acquireSource2D();
	UnsignedInt acquireSource3D();
	UnsignedInt acquireSourceStream();
	void recycleSource(OpenALPlayingAudio *audio);

	OpenALPlayingAudio *allocatePlayingAudio();
	void releasePlayingAudio(OpenALPlayingAudio *release);
	OpenALPlayingAudio *findPlayingAudioFrom(UnsignedInt sourceHandle, UnsignedInt flags);
	AudioEventRTS *findLowestPrioritySound(AudioEventRTS *event);
	Bool killLowestPrioritySoundImmediately(AudioEventRTS *event);

	void adjustPlayingVolume(OpenALPlayingAudio *audio);
	Real getEffectiveVolume(AudioEventRTS *event) const;
	Real getCategoryVolume(const AudioEventRTS *event) const;
	void applyAllPlayingVolumes();

	void *m_alDevice = nullptr;
	void *m_alContext = nullptr;
	Bool m_deviceOpen = FALSE;
	Bool m_virtualMode = FALSE;
	Bool m_forceVirtualMode = FALSE;
	Bool m_ambientPaused = FALSE;

	std::vector<AsciiString> m_providers;
	UnsignedInt m_selectedProvider = PROVIDER_ERROR;
	UnsignedInt m_selectedSpeakerType = 0;
	AsciiString m_pref3DProvider;
	AsciiString m_prefSpeaker;

	std::list<UnsignedInt> m_available2DSources;
	std::list<UnsignedInt> m_available3DSources;
	std::list<UnsignedInt> m_availableStreamSources;

	std::list<OpenALPlayingAudio *> m_playingSounds;
	std::list<OpenALPlayingAudio *> m_playing3DSounds;
	std::list<OpenALPlayingAudio *> m_playingStreams;
	std::list<OpenALPlayingAudio *> m_fadingAudio;
	std::list<OpenALPlayingAudio *> m_stoppedAudio;
	std::list<OpenALPlayingAudio *> m_forcePlayedAudio;

	OpenALBufferCache *m_bufferCache = nullptr;

	UnsignedInt m_num2DSamples = 0;
	UnsignedInt m_num3DSamples = 0;
	UnsignedInt m_numStreams = 0;
	UnsignedInt m_nextVirtualSourceId = 1;
};

AudioManager *CreateOpenALAudioManager();

#endif // _OPENAL_AUDIO_MANAGER_H_
