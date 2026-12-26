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

// FILE: OpenALAudioDecoder.cpp ///////////////////////////////////////////////////////////////////
// FFmpeg-backed audio decoder (WAV, MP3, IMA-ADPCM, etc.) for OpenALAudioDevice.
// Compatible with FFmpeg 7/8 AVChannelLayout and SwrContext APIs.
///////////////////////////////////////////////////////////////////////////////////////////////////

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/avutil.h>
#include <libavutil/channel_layout.h>
#include <libavutil/error.h>
#include <libavutil/frame.h>
#include <libavutil/mem.h>
#include <libavutil/opt.h>
#include <libswresample/swresample.h>
}

#include "OpenALAudioDevice/OpenALAudioDecoder.h"
#include "Common/FileSystem.h"
#include "Common/file.h"

namespace
{

constexpr int kAvioBufferSize = 16384;

struct MemoryIOState
{
	const uint8_t *data = nullptr;
	int64_t size = 0;
	int64_t pos = 0;
};

int memoryReadPacket(void *opaque, uint8_t *buf, int bufSize)
{
	auto *state = static_cast<MemoryIOState *>(opaque);
	if (!state || !state->data || bufSize <= 0)
	{
		return AVERROR_EOF;
	}

	const int64_t remaining = state->size - state->pos;
	if (remaining <= 0)
	{
		return AVERROR_EOF;
	}

	const int toRead = static_cast<int>(std::min<int64_t>(remaining, bufSize));
	std::memcpy(buf, state->data + state->pos, static_cast<size_t>(toRead));
	state->pos += toRead;
	return toRead;
}

int64_t memorySeek(void *opaque, int64_t offset, int whence)
{
	auto *state = static_cast<MemoryIOState *>(opaque);
	if (!state)
	{
		return AVERROR(EINVAL);
	}

	if (whence == AVSEEK_SIZE)
	{
		return state->size;
	}

	const int baseWhence = whence & ~AVSEEK_FORCE;
	int64_t target = 0;
	switch (baseWhence)
	{
		case SEEK_SET:
			target = offset;
			break;
		case SEEK_CUR:
			target = state->pos + offset;
			break;
		case SEEK_END:
			target = state->size + offset;
			break;
		default:
			return AVERROR(EINVAL);
	}

	if (target < 0 || target > state->size)
	{
		return AVERROR(EINVAL);
	}

	state->pos = target;
	return state->pos;
}

struct EngineFileIOState
{
	File *file = nullptr;
	int64_t size = 0;
};

int engineFileReadPacket(void *opaque, uint8_t *buf, int bufSize)
{
	auto *state = static_cast<EngineFileIOState *>(opaque);
	if (!state || !state->file || bufSize <= 0)
	{
		return AVERROR_EOF;
	}

	const Int bytesRead = state->file->read(buf, bufSize);
	if (bytesRead <= 0)
	{
		return AVERROR_EOF;
	}
	return static_cast<int>(bytesRead);
}

int64_t engineFileSeek(void *opaque, int64_t offset, int whence)
{
	auto *state = static_cast<EngineFileIOState *>(opaque);
	if (!state || !state->file)
	{
		return AVERROR(EINVAL);
	}

	if (whence == AVSEEK_SIZE)
	{
		return state->size;
	}

	const int baseWhence = whence & ~AVSEEK_FORCE;
	File::seekMode mode = File::START;
	switch (baseWhence)
	{
		case SEEK_SET:
			mode = File::START;
			break;
		case SEEK_CUR:
			mode = File::CURRENT;
			break;
		case SEEK_END:
			mode = File::END;
			break;
		default:
			return AVERROR(EINVAL);
	}

	const Int newPos = state->file->seek(static_cast<Int>(offset), mode);
	if (newPos < 0)
	{
		return AVERROR(EINVAL);
	}
	return static_cast<int64_t>(newPos);
}

struct FFmpegDecodeGuard
{
	AVIOContext *avioCtx = nullptr;
	AVFormatContext *fmtCtx = nullptr;
	AVCodecContext *codecCtx = nullptr;
	SwrContext *swrCtx = nullptr;
	AVFrame *frame = nullptr;
	AVPacket *packet = nullptr;
	AVChannelLayout inLayout{};
	AVChannelLayout outLayout{};
	bool hasInLayout = false;
	bool hasOutLayout = false;

	~FFmpegDecodeGuard()
	{
		if (packet)
		{
			av_packet_free(&packet);
		}
		if (frame)
		{
			av_frame_free(&frame);
		}
		if (swrCtx)
		{
			swr_free(&swrCtx);
		}
		if (hasInLayout)
		{
			av_channel_layout_uninit(&inLayout);
		}
		if (hasOutLayout)
		{
			av_channel_layout_uninit(&outLayout);
		}
		if (codecCtx)
		{
			avcodec_free_context(&codecCtx);
		}
		if (fmtCtx)
		{
			avformat_close_input(&fmtCtx);
		}
		if (avioCtx)
		{
			av_freep(&avioCtx->buffer);
			avio_context_free(&avioCtx);
		}
	}
};

std::string normalizePathForPosix(const AsciiString &path)
{
	std::string native(path.str());
	std::replace(native.begin(), native.end(), '\\', '/');
	return native;
}

Bool loadPosixFileToMemory(const AsciiString &path, std::vector<UnsignedByte> &outBytes)
{
	const std::string nativePath = normalizePathForPosix(path);
	std::ifstream ifs(nativePath, std::ios::binary | std::ios::ate);
	if (!ifs.is_open())
	{
		return FALSE;
	}

	const std::streampos endPos = ifs.tellg();
	if (endPos <= 0)
	{
		return FALSE;
	}

	outBytes.resize(static_cast<size_t>(endPos));
	ifs.seekg(0, std::ios::beg);
	if (!ifs.read(reinterpret_cast<char *>(outBytes.data()), endPos))
	{
		outBytes.clear();
		return FALSE;
	}
	return TRUE;
}

Bool openFormatWithCustomIO(
	FFmpegDecodeGuard &guard,
	void *opaque,
	int (*readPacket)(void *, uint8_t *, int),
	int64_t (*seekFunc)(void *, int64_t, int))
{
	auto *ioBuffer = static_cast<uint8_t *>(av_malloc(kAvioBufferSize));
	if (!ioBuffer)
	{
		return FALSE;
	}

	guard.avioCtx = avio_alloc_context(
		ioBuffer,
		kAvioBufferSize,
		0,
		opaque,
		readPacket,
		nullptr,
		seekFunc);
	if (!guard.avioCtx)
	{
		av_free(ioBuffer);
		return FALSE;
	}

	guard.fmtCtx = avformat_alloc_context();
	if (!guard.fmtCtx)
	{
		return FALSE;
	}

	guard.fmtCtx->pb = guard.avioCtx;
	guard.fmtCtx->flags |= AVFMT_FLAG_CUSTOM_IO;

	if (avformat_open_input(&guard.fmtCtx, nullptr, nullptr, nullptr) < 0)
	{
		// On failure, avformat_open_input frees fmtCtx and sets it to nullptr.
		return FALSE;
	}

	if (avformat_find_stream_info(guard.fmtCtx, nullptr) < 0)
	{
		return FALSE;
	}

	return TRUE;
}

Bool decodeOpenedFormat(FFmpegDecodeGuard &guard, DecodedAudioData &out, Bool forceMono)
{
	out.samples.clear();
	out.sampleRate = 0;
	out.channels = 0;
	out.durationMS = 0.0f;

	const int streamIndex = av_find_best_stream(
		guard.fmtCtx,
		AVMEDIA_TYPE_AUDIO,
		-1,
		-1,
		nullptr,
		0);
	if (streamIndex < 0)
	{
		return FALSE;
	}

	AVStream *stream = guard.fmtCtx->streams[streamIndex];
	const AVCodec *codec = avcodec_find_decoder(stream->codecpar->codec_id);
	if (!codec)
	{
		return FALSE;
	}

	guard.codecCtx = avcodec_alloc_context3(codec);
	if (!guard.codecCtx)
	{
		return FALSE;
	}

	if (avcodec_parameters_to_context(guard.codecCtx, stream->codecpar) < 0)
	{
		return FALSE;
	}

	if (avcodec_open2(guard.codecCtx, codec, nullptr) < 0)
	{
		return FALSE;
	}

	if (guard.codecCtx->sample_rate <= 0)
	{
		return FALSE;
	}

	if (guard.codecCtx->ch_layout.nb_channels > 0)
	{
		if (av_channel_layout_copy(&guard.inLayout, &guard.codecCtx->ch_layout) < 0)
		{
			return FALSE;
		}
	}
	else
	{
		av_channel_layout_default(&guard.inLayout, 1);
	}
	guard.hasInLayout = true;

	const int outChannels = forceMono ? 1 : std::min<int>(guard.inLayout.nb_channels, 2);
	av_channel_layout_default(&guard.outLayout, outChannels);
	guard.hasOutLayout = true;

	const int outSampleRate = guard.codecCtx->sample_rate;
	if (swr_alloc_set_opts2(
			&guard.swrCtx,
			&guard.outLayout,
			AV_SAMPLE_FMT_S16,
			outSampleRate,
			&guard.inLayout,
			guard.codecCtx->sample_fmt,
			guard.codecCtx->sample_rate,
			0,
			nullptr) < 0)
	{
		return FALSE;
	}

	if (swr_init(guard.swrCtx) < 0)
	{
		return FALSE;
	}

	guard.frame = av_frame_alloc();
	guard.packet = av_packet_alloc();
	if (!guard.frame || !guard.packet)
	{
		return FALSE;
	}

	auto convertAndAppendFrame = [&](const AVFrame *srcFrame) -> Bool
	{
		const int maxOutSamples = swr_get_out_samples(guard.swrCtx, srcFrame->nb_samples);
		if (maxOutSamples <= 0)
		{
			return TRUE;
		}

		const size_t prevCount = out.samples.size();
		out.samples.resize(prevCount + static_cast<size_t>(maxOutSamples) * static_cast<size_t>(outChannels));

		uint8_t *outPlanes[1] = {
			reinterpret_cast<uint8_t *>(out.samples.data() + prevCount)
		};

		const int converted = swr_convert(
			guard.swrCtx,
			outPlanes,
			maxOutSamples,
			const_cast<const uint8_t **>(srcFrame->extended_data),
			srcFrame->nb_samples);

		if (converted < 0)
		{
			out.samples.resize(prevCount);
			return FALSE;
		}

		out.samples.resize(prevCount + static_cast<size_t>(converted) * static_cast<size_t>(outChannels));
		return TRUE;
	};

	auto drainDecoder = [&]() -> Bool
	{
		while (true)
		{
			const int recvErr = avcodec_receive_frame(guard.codecCtx, guard.frame);
			if (recvErr == AVERROR(EAGAIN) || recvErr == AVERROR_EOF)
			{
				return TRUE;
			}
			if (recvErr < 0)
			{
				return FALSE;
			}

			if (!convertAndAppendFrame(guard.frame))
			{
				av_frame_unref(guard.frame);
				return FALSE;
			}
			av_frame_unref(guard.frame);
		}
	};

	while (av_read_frame(guard.fmtCtx, guard.packet) >= 0)
	{
		if (guard.packet->stream_index == streamIndex)
		{
			const int sendErr = avcodec_send_packet(guard.codecCtx, guard.packet);
			if (sendErr >= 0)
			{
				if (!drainDecoder())
				{
					av_packet_unref(guard.packet);
					return FALSE;
				}
			}
		}
		av_packet_unref(guard.packet);
	}

	// Flush decoder
	if (avcodec_send_packet(guard.codecCtx, nullptr) >= 0)
	{
		if (!drainDecoder())
		{
			return FALSE;
		}
	}

	// Flush resampler delay buffer
	const int remainingOut = swr_get_out_samples(guard.swrCtx, 0);
	if (remainingOut > 0)
	{
		const size_t prevCount = out.samples.size();
		out.samples.resize(prevCount + static_cast<size_t>(remainingOut) * static_cast<size_t>(outChannels));
		uint8_t *outPlanes[1] = {
			reinterpret_cast<uint8_t *>(out.samples.data() + prevCount)
		};
		const int flushed = swr_convert(guard.swrCtx, outPlanes, remainingOut, nullptr, 0);
		if (flushed > 0)
		{
			out.samples.resize(prevCount + static_cast<size_t>(flushed) * static_cast<size_t>(outChannels));
		}
		else
		{
			out.samples.resize(prevCount);
		}
	}

	if (out.samples.empty())
	{
		return FALSE;
	}

	out.sampleRate = outSampleRate;
	out.channels = outChannels;
	const double totalFrames = static_cast<double>(out.samples.size()) / static_cast<double>(outChannels);
	out.durationMS = static_cast<Real>((totalFrames * 1000.0) / static_cast<double>(outSampleRate));
	return TRUE;
}

Real probeOpenedDurationMS(FFmpegDecodeGuard &guard)
{
	const int streamIndex = av_find_best_stream(
		guard.fmtCtx,
		AVMEDIA_TYPE_AUDIO,
		-1,
		-1,
		nullptr,
		0);
	if (streamIndex < 0)
	{
		return 0.0f;
	}

	AVStream *stream = guard.fmtCtx->streams[streamIndex];
	if (stream->duration != AV_NOPTS_VALUE && stream->duration > 0)
	{
		const double seconds = static_cast<double>(stream->duration) * av_q2d(stream->time_base);
		return static_cast<Real>(seconds * 1000.0);
	}

	if (guard.fmtCtx->duration != AV_NOPTS_VALUE && guard.fmtCtx->duration > 0)
	{
		const double seconds = static_cast<double>(guard.fmtCtx->duration) / static_cast<double>(AV_TIME_BASE);
		return static_cast<Real>(seconds * 1000.0);
	}

	// Fallback to decoding if container header lacks duration metadata.
	DecodedAudioData decoded;
	if (decodeOpenedFormat(guard, decoded, FALSE))
	{
		return decoded.durationMS;
	}
	return 0.0f;
}

} // namespace

//-------------------------------------------------------------------------------------------------
Bool OpenALAudioDecoder::decodeFromMemory(
	const UnsignedByte *data,
	size_t size,
	DecodedAudioData &out,
	Bool forceMono)
{
	if (!data || size == 0)
	{
		return FALSE;
	}

	MemoryIOState ioState;
	ioState.data = data;
	ioState.size = static_cast<int64_t>(size);
	ioState.pos = 0;

	FFmpegDecodeGuard guard;
	if (!openFormatWithCustomIO(guard, &ioState, &memoryReadPacket, &memorySeek))
	{
		return FALSE;
	}

	return decodeOpenedFormat(guard, out, forceMono);
}

//-------------------------------------------------------------------------------------------------
Bool OpenALAudioDecoder::decodeFromFile(
	File *file,
	DecodedAudioData &out,
	Bool forceMono)
{
	if (!file)
	{
		return FALSE;
	}

	file->seek(0, File::START);

	EngineFileIOState ioState;
	ioState.file = file;
	ioState.size = static_cast<int64_t>(file->size());

	FFmpegDecodeGuard guard;
	if (!openFormatWithCustomIO(guard, &ioState, &engineFileReadPacket, &engineFileSeek))
	{
		return FALSE;
	}

	return decodeOpenedFormat(guard, out, forceMono);
}

//-------------------------------------------------------------------------------------------------
Bool OpenALAudioDecoder::decodeFromPath(
	const AsciiString &path,
	DecodedAudioData &out,
	Bool forceMono)
{
	if (path.isEmpty())
	{
		return FALSE;
	}

	if (TheFileSystem)
	{
		File *file = TheFileSystem->openFile(path.str(), File::READ | File::BINARY);
		if (file)
		{
			const Bool ok = decodeFromFile(file, out, forceMono);
			file->close();
			if (ok)
			{
				return TRUE;
			}
		}
	}

	std::vector<UnsignedByte> rawBytes;
	if (!loadPosixFileToMemory(path, rawBytes))
	{
		return FALSE;
	}

	return decodeFromMemory(rawBytes.data(), rawBytes.size(), out, forceMono);
}

//-------------------------------------------------------------------------------------------------
Real OpenALAudioDecoder::probeDurationMS(const AsciiString &path)
{
	if (path.isEmpty())
	{
		return 0.0f;
	}

	if (TheFileSystem)
	{
		File *file = TheFileSystem->openFile(path.str(), File::READ | File::BINARY);
		if (file)
		{
			file->seek(0, File::START);
			EngineFileIOState ioState;
			ioState.file = file;
			ioState.size = static_cast<int64_t>(file->size());

			FFmpegDecodeGuard guard;
			Real ms = 0.0f;
			if (openFormatWithCustomIO(guard, &ioState, &engineFileReadPacket, &engineFileSeek))
			{
				ms = probeOpenedDurationMS(guard);
			}
			file->close();
			if (ms > 0.0f)
			{
				return ms;
			}
		}
	}

	std::vector<UnsignedByte> rawBytes;
	if (!loadPosixFileToMemory(path, rawBytes))
	{
		return 0.0f;
	}

	MemoryIOState ioState;
	ioState.data = rawBytes.data();
	ioState.size = static_cast<int64_t>(rawBytes.size());
	ioState.pos = 0;

	FFmpegDecodeGuard guard;
	if (!openFormatWithCustomIO(guard, &ioState, &memoryReadPacket, &memorySeek))
	{
		return 0.0f;
	}

	return probeOpenedDurationMS(guard);
}
