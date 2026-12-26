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

// FILE: VideoDevice/FFmpeg/FFmpegVideoPlayer.h ///////////////////////////////
// Linux native FFmpeg video playback implementation replacing RAD Bink SDK.
///////////////////////////////////////////////////////////////////////////////

#pragma once

#ifndef __VIDEODEVICE_FFMPEG_FFMPEGVIDEOPLAYER_H_
#define __VIDEODEVICE_FFMPEG_FFMPEGVIDEOPLAYER_H_

#include <cstdint>
#include <vector>

#include "GameClient/VideoPlayer.h"

struct AVCodecContext;
struct AVFormatContext;
struct AVFrame;
struct AVIOContext;
struct AVPacket;
class File;
class FFmpegVideoPlayer;

//=============================================================================
// NullVideoStream
//=============================================================================
/** Graceful fallback stream returned when a video file is absent or unplayable,
 *  ensuring startup logos, campaign briefings, and menu videos never hang. */
class NullVideoStream : public VideoStream
{
	friend class FFmpegVideoPlayer;

protected:
	NullVideoStream();
	virtual ~NullVideoStream();

	void attachToPlayer( VideoPlayer *player, VideoStream *nextStream );

public:
	virtual void	update( void ) override;
	virtual Bool	isFrameReady( void ) override;
	virtual void	frameDecompress( void ) override;
	virtual void	frameRender( VideoBuffer *buffer ) override;
	virtual void	frameNext( void ) override;
	virtual Int		frameIndex( void ) override;
	virtual Int		frameCount( void ) override;
	virtual void	frameGoto( Int index ) override;
	virtual Int		height( void ) override;
	virtual Int		width( void ) override;

	void			renderFrame( VideoBuffer *buffer ) { frameRender( buffer ); }
};

//=============================================================================
// FFmpegVideoStream
//=============================================================================
/** FFmpeg-backed video stream supporting .bik and any libavformat/libavcodec
 *  decodable container, from either an OS path, an engine File*, or a memory
 *  buffer via custom AVIOContext. */
class FFmpegVideoStream : public VideoStream
{
	friend class FFmpegVideoPlayer;

protected:
	struct IOState
	{
		File						*file;
		Bool						ownsFile;
		std::vector<uint8_t>		memoryBuffer;
		Int64						memoryPos;
		Bool						isMemory;

		IOState()
		: file( NULL ),
		  ownsFile( FALSE ),
		  memoryPos( 0 ),
		  isMemory( FALSE )
		{
		}
	};

	AVFormatContext	*m_fmtCtx;
	AVCodecContext	*m_codecCtx;
	AVIOContext		*m_avioCtx;
	AVPacket		*m_packet;
	AVFrame			*m_frame;
	IOState			*m_ioState;

	Int				m_videoStreamIndex;
	Int				m_width;
	Int				m_height;
	Int				m_frameIndex;
	Int				m_frameCount;
	Int				m_decodedCount;
	double			m_frameDurationMs;
	UnsignedInt		m_nextFrameTimeMs;
	Bool			m_frameDecoded;
	Bool			m_hasValidFrame;
	Bool			m_eofReached;
	Bool			m_decoderFlushed;
	Bool			m_paused;

	FFmpegVideoStream();
	virtual ~FFmpegVideoStream();

	void attachToPlayer( VideoPlayer *player, VideoStream *nextStream );
	Bool openPath( const char *filePath );
	Bool openCustomIO( IOState *ioState );
	Bool initDecoder( void );
	Bool decodeNextVideoFrame( void );
	void cleanup( void );

public:
	virtual void	update( void ) override;
	virtual Bool	isFrameReady( void ) override;
	virtual void	frameDecompress( void ) override;
	virtual void	frameRender( VideoBuffer *buffer ) override;
	virtual void	frameNext( void ) override;
	virtual Int		frameIndex( void ) override;
	virtual Int		frameCount( void ) override;
	virtual void	frameGoto( Int index ) override;
	virtual Int		height( void ) override;
	virtual Int		width( void ) override;

	void			renderFrame( VideoBuffer *buffer ) { frameRender( buffer ); }
	void			setPaused( Bool paused ) { m_paused = paused; }
	Bool			isPaused( void ) const { return m_paused; }

	/// Convert an AVFrame (YUV420P/YUVJ420P/YUV422P/YUV444P/YUVA420P/RGB/RGBA/GRAY8)
	/// into a locked VideoBuffer using BT.601 YUV->RGB conversion (no libswscale required).
	static Bool		convertFrameToBuffer( const AVFrame *frame, VideoBuffer *buffer );
};

//=============================================================================
// FFmpegVideoPlayer
//=============================================================================
/** FFmpeg-backed VideoPlayer implementation replacing BinkVideoPlayer on Linux. */
class FFmpegVideoPlayer : public VideoPlayer
{
protected:
	Bool	m_hasAudioProvider;
	Bool	m_useNullFallback;

	VideoStreamInterface*	openInternal( AsciiString movieTitle, Bool loadToMemory );
	VideoStreamInterface*	tryOpenCandidatePath( const char *path, Bool loadToMemory );
	VideoStreamInterface*	createNullStream( void );

public:
	FFmpegVideoPlayer();
	virtual ~FFmpegVideoPlayer();

	// SubsystemInterface / VideoPlayerInterface
	virtual void	init( void ) override;
	virtual void	reset( void ) override;
	virtual void	update( void ) override;
	virtual void	deinit( void ) override;

	virtual void	loseFocus( void ) override;
	virtual void	regainFocus( void ) override;

	virtual VideoStreamInterface*	open( AsciiString movieTitle ) override;
	virtual VideoStreamInterface*	load( AsciiString movieTitle ) override;
	virtual void					notifyVideoPlayerOfNewProvider( Bool nowHasValid ) override;

	// Extended Linux/FFmpeg helpers
	VideoStreamInterface*	openToMemory( AsciiString movieTitle );
	VideoStreamInterface*	openFile( const char *filePath, Bool loadToMemory = FALSE );
	VideoStreamInterface*	openFromFile( File *file, Bool loadToMemory = FALSE, Bool takeOwnership = TRUE );

	void	setUseNullFallback( Bool enable ) { m_useNullFallback = enable; }
	Bool	getUseNullFallback( void ) const { return m_useNullFallback; }
	Bool	hasAudioProvider( void ) const { return m_hasAudioProvider; }
};

/// Factory function creating an FFmpegVideoPlayer instance.
VideoPlayerInterface* CreateFFmpegVideoPlayer( void );

#endif // __VIDEODEVICE_FFMPEG_FFMPEGVIDEOPLAYER_H_
