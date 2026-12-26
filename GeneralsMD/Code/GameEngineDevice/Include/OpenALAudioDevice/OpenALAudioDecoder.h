/*
**	Command & Conquer Generals Zero Hour(tm)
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

// FILE: OpenALAudioDecoder.h /////////////////////////////////////////////////////////////////////
// FFmpeg-backed audio decoder (WAV, MP3, IMA-ADPCM, etc.) for OpenALAudioDevice.
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#ifndef _OPENAL_AUDIO_DECODER_H_
#define _OPENAL_AUDIO_DECODER_H_

#include "Lib/BaseType.h"
#include "Common/AsciiString.h"

#include <cstddef>
#include <cstdint>
#include <vector>

class File;

struct DecodedAudioData
{
	std::vector<int16_t> samples;
	Int sampleRate = 0;
	Int channels = 0;
	Real durationMS = 0.0f;

	UnsignedInt byteSize() const
	{
		return static_cast<UnsignedInt>(samples.size() * sizeof(int16_t));
	}

	Bool isValid() const
	{
		return !samples.empty() && sampleRate > 0 && (channels == 1 || channels == 2);
	}
};

class OpenALAudioDecoder
{
public:
	/// Decode any FFmpeg-supported audio stream from an in-memory byte buffer
	/// into interleaved 16-bit signed PCM.
	/// When forceMono is true, multi-channel audio is downmixed to 1 channel
	/// for OpenAL 3D spatialization.
	static Bool decodeFromMemory(
		const UnsignedByte *data,
		size_t size,
		DecodedAudioData &out,
		Bool forceMono = FALSE);

	/// Decode an audio stream from an open engine File* (local file or .BIG archive entry)
	/// using a custom FFmpeg AVIOContext. Does not close the File*.
	static Bool decodeFromFile(
		File *file,
		DecodedAudioData &out,
		Bool forceMono = FALSE);

	/// Decode an audio stream by engine path (via TheFileSystem if available,
	/// with POSIX path fallback for standalone tools/tests).
	static Bool decodeFromPath(
		const AsciiString &path,
		DecodedAudioData &out,
		Bool forceMono = FALSE);

	/// Probe the duration in milliseconds of an audio file without uploading to OpenAL.
	static Real probeDurationMS(const AsciiString &path);
};

#endif // _OPENAL_AUDIO_DECODER_H_
