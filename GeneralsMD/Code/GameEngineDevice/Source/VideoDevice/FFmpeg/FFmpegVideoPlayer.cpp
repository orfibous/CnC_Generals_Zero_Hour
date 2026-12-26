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

// FILE: VideoDevice/FFmpeg/FFmpegVideoPlayer.cpp /////////////////////////////
// Linux native FFmpeg video playback implementation replacing RAD Bink SDK.
///////////////////////////////////////////////////////////////////////////////

#include "VideoDevice/FFmpeg/FFmpegVideoPlayer.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include <Platform/PlatformCompat.h>

#include "Common/Debug.h"
#include "Common/FileSystem.h"
#include "Common/GlobalData.h"
#include "Common/Registry.h"
#include "Common/file.h"

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/avutil.h>
#include <libavutil/imgutils.h>
#include <libavutil/mem.h>
#include <libavutil/pixfmt.h>
}

namespace {

constexpr int kAvioBufferSize = 32768;

inline uint8_t clampByte( int value )
{
	if ( value < 0 )
		return 0;
	if ( value > 255 )
		return 255;
	return static_cast<uint8_t>( value );
}

inline void writePixelX8R8G8B8( uint8_t *dst, uint8_t r, uint8_t g, uint8_t b )
{
	const uint32_t px = 0xFF000000u |
	                    ( static_cast<uint32_t>( r ) << 16 ) |
	                    ( static_cast<uint32_t>( g ) << 8 ) |
	                    static_cast<uint32_t>( b );
	std::memcpy( dst, &px, sizeof( px ) );
}

inline void writePixelR8G8B8( uint8_t *dst, uint8_t r, uint8_t g, uint8_t b )
{
	// Matches Direct3D D3DFMT_R8G8B8 / BINKSURFACE24 (little-endian B, G, R)
	dst[ 0 ] = b;
	dst[ 1 ] = g;
	dst[ 2 ] = r;
}

inline void writePixelR5G6B5( uint8_t *dst, uint8_t r, uint8_t g, uint8_t b )
{
	const uint16_t px = static_cast<uint16_t>(
	    ( ( static_cast<uint16_t>( r >> 3 ) & 0x1Fu ) << 11 ) |
	    ( ( static_cast<uint16_t>( g >> 2 ) & 0x3Fu ) << 5 ) |
	    ( static_cast<uint16_t>( b >> 3 ) & 0x1Fu ) );
	std::memcpy( dst, &px, sizeof( px ) );
}

inline void writePixelX1R5G5B5( uint8_t *dst, uint8_t r, uint8_t g, uint8_t b )
{
	const uint16_t px = static_cast<uint16_t>(
	    0x8000u |
	    ( ( static_cast<uint16_t>( r >> 3 ) & 0x1Fu ) << 10 ) |
	    ( ( static_cast<uint16_t>( g >> 3 ) & 0x1Fu ) << 5 ) |
	    ( static_cast<uint16_t>( b >> 3 ) & 0x1Fu ) );
	std::memcpy( dst, &px, sizeof( px ) );
}

template <typename PixelWriter>
void convertYuvPlanar( const AVFrame *frame,
                       uint8_t *dstBase,
                       UnsignedInt dstPitch,
                       UnsignedInt copyW,
                       UnsignedInt copyH,
                       UnsignedInt bpp,
                       int chromaShiftX,
                       int chromaShiftY,
                       bool fullRange,
                       PixelWriter writePixel )
{
	const uint8_t *yPlane = frame->data[ 0 ];
	const uint8_t *uPlane = frame->data[ 1 ];
	const uint8_t *vPlane = frame->data[ 2 ];
	const int yStride = frame->linesize[ 0 ];
	const int uStride = frame->linesize[ 1 ];
	const int vStride = frame->linesize[ 2 ];

	for ( UnsignedInt row = 0; row < copyH; ++row )
	{
		const uint8_t *yRow = yPlane + static_cast<ptrdiff_t>( row ) * yStride;
		const uint8_t *uRow = uPlane + static_cast<ptrdiff_t>( row >> chromaShiftY ) * uStride;
		const uint8_t *vRow = vPlane + static_cast<ptrdiff_t>( row >> chromaShiftY ) * vStride;
		uint8_t *dstRow = dstBase + static_cast<size_t>( row ) * dstPitch;

		for ( UnsignedInt col = 0; col < copyW; ++col )
		{
			const int yVal = static_cast<int>( yRow[ col ] );
			const int uVal = static_cast<int>( uRow[ col >> chromaShiftX ] ) - 128;
			const int vVal = static_cast<int>( vRow[ col >> chromaShiftX ] ) - 128;

			int r = 0;
			int g = 0;
			int b = 0;
			if ( fullRange )
			{
				// BT.601 full-range (JPEG / MJPEG)
				const int y256 = yVal << 8;
				r = ( y256 + 359 * vVal + 128 ) >> 8;
				g = ( y256 - 88 * uVal - 183 * vVal + 128 ) >> 8;
				b = ( y256 + 454 * uVal + 128 ) >> 8;
			}
			else
			{
				// BT.601 limited-range (Studio swing, standard MPEG / Bink)
				const int c298 = 298 * ( yVal - 16 );
				r = ( c298 + 409 * vVal + 128 ) >> 8;
				g = ( c298 - 100 * uVal - 208 * vVal + 128 ) >> 8;
				b = ( c298 + 516 * uVal + 128 ) >> 8;
			}

			writePixel( dstRow + static_cast<size_t>( col ) * bpp,
			            clampByte( r ), clampByte( g ), clampByte( b ) );
		}
	}
}

template <typename PixelWriter>
void convertPackedRgb( const AVFrame *frame,
                       uint8_t *dstBase,
                       UnsignedInt dstPitch,
                       UnsignedInt copyW,
                       UnsignedInt copyH,
                       UnsignedInt dstBpp,
                       UnsignedInt srcBpp,
                       int rOff,
                       int gOff,
                       int bOff,
                       PixelWriter writePixel )
{
	const uint8_t *srcBase = frame->data[ 0 ];
	const int srcStride = frame->linesize[ 0 ];

	for ( UnsignedInt row = 0; row < copyH; ++row )
	{
		const uint8_t *srcRow = srcBase + static_cast<ptrdiff_t>( row ) * srcStride;
		uint8_t *dstRow = dstBase + static_cast<size_t>( row ) * dstPitch;

		for ( UnsignedInt col = 0; col < copyW; ++col )
		{
			const uint8_t *px = srcRow + static_cast<size_t>( col ) * srcBpp;
			writePixel( dstRow + static_cast<size_t>( col ) * dstBpp,
			            px[ rOff ], px[ gOff ], px[ bOff ] );
		}
	}
}

template <typename PixelWriter>
void convertGray8( const AVFrame *frame,
                   uint8_t *dstBase,
                   UnsignedInt dstPitch,
                   UnsignedInt copyW,
                   UnsignedInt copyH,
                   UnsignedInt dstBpp,
                   PixelWriter writePixel )
{
	const uint8_t *srcBase = frame->data[ 0 ];
	const int srcStride = frame->linesize[ 0 ];

	for ( UnsignedInt row = 0; row < copyH; ++row )
	{
		const uint8_t *srcRow = srcBase + static_cast<ptrdiff_t>( row ) * srcStride;
		uint8_t *dstRow = dstBase + static_cast<size_t>( row ) * dstPitch;

		for ( UnsignedInt col = 0; col < copyW; ++col )
		{
			const uint8_t luma = srcRow[ col ];
			writePixel( dstRow + static_cast<size_t>( col ) * dstBpp, luma, luma, luma );
		}
	}
}

template <typename PixelWriter>
Bool dispatchSourceFormat( const AVFrame *frame,
                           uint8_t *dstBase,
                           UnsignedInt dstPitch,
                           UnsignedInt copyW,
                           UnsignedInt copyH,
                           UnsignedInt dstBpp,
                           PixelWriter writePixel )
{
	const bool isFullRange = ( frame->color_range == AVCOL_RANGE_JPEG );

	switch ( static_cast<AVPixelFormat>( frame->format ) )
	{
		case AV_PIX_FMT_YUV420P:
		case AV_PIX_FMT_YUVA420P:
			convertYuvPlanar( frame, dstBase, dstPitch, copyW, copyH, dstBpp, 1, 1, isFullRange, writePixel );
			return TRUE;

		case AV_PIX_FMT_YUVJ420P:
			convertYuvPlanar( frame, dstBase, dstPitch, copyW, copyH, dstBpp, 1, 1, true, writePixel );
			return TRUE;

		case AV_PIX_FMT_YUV422P:
			convertYuvPlanar( frame, dstBase, dstPitch, copyW, copyH, dstBpp, 1, 0, isFullRange, writePixel );
			return TRUE;

		case AV_PIX_FMT_YUVJ422P:
			convertYuvPlanar( frame, dstBase, dstPitch, copyW, copyH, dstBpp, 1, 0, true, writePixel );
			return TRUE;

		case AV_PIX_FMT_YUV444P:
			convertYuvPlanar( frame, dstBase, dstPitch, copyW, copyH, dstBpp, 0, 0, isFullRange, writePixel );
			return TRUE;

		case AV_PIX_FMT_YUVJ444P:
			convertYuvPlanar( frame, dstBase, dstPitch, copyW, copyH, dstBpp, 0, 0, true, writePixel );
			return TRUE;

		case AV_PIX_FMT_RGB24:
			convertPackedRgb( frame, dstBase, dstPitch, copyW, copyH, dstBpp, 3, 0, 1, 2, writePixel );
			return TRUE;

		case AV_PIX_FMT_BGR24:
			convertPackedRgb( frame, dstBase, dstPitch, copyW, copyH, dstBpp, 3, 2, 1, 0, writePixel );
			return TRUE;

		case AV_PIX_FMT_RGBA:
		case AV_PIX_FMT_RGB0:
			convertPackedRgb( frame, dstBase, dstPitch, copyW, copyH, dstBpp, 4, 0, 1, 2, writePixel );
			return TRUE;

		case AV_PIX_FMT_BGRA:
		case AV_PIX_FMT_BGR0:
			convertPackedRgb( frame, dstBase, dstPitch, copyW, copyH, dstBpp, 4, 2, 1, 0, writePixel );
			return TRUE;

		case AV_PIX_FMT_ARGB:
		case AV_PIX_FMT_0RGB:
			convertPackedRgb( frame, dstBase, dstPitch, copyW, copyH, dstBpp, 4, 1, 2, 3, writePixel );
			return TRUE;

		case AV_PIX_FMT_ABGR:
		case AV_PIX_FMT_0BGR:
			convertPackedRgb( frame, dstBase, dstPitch, copyW, copyH, dstBpp, 4, 3, 2, 1, writePixel );
			return TRUE;

		case AV_PIX_FMT_GRAY8:
			convertGray8( frame, dstBase, dstPitch, copyW, copyH, dstBpp, writePixel );
			return TRUE;

		default:
			return FALSE;
	}
}

std::string normalizePathSlashes( const std::string &path )
{
	std::string out = path;
	for ( char &ch : out )
	{
		if ( ch == '\\' )
			ch = '/';
	}
	return out;
}

Bool readWholeOSFile( const char *path, std::vector<uint8_t> &outData )
{
	if ( !path || path[ 0 ] == '\0' )
		return FALSE;

	FILE *fp = std::fopen( path, "rb" );
	if ( !fp )
		return FALSE;

	if ( std::fseek( fp, 0, SEEK_END ) != 0 )
	{
		std::fclose( fp );
		return FALSE;
	}
	const long len = std::ftell( fp );
	if ( len <= 0 )
	{
		std::fclose( fp );
		return FALSE;
	}
	std::rewind( fp );

	outData.resize( static_cast<size_t>( len ) );
	const size_t nRead = std::fread( outData.data(), 1, outData.size(), fp );
	std::fclose( fp );

	if ( nRead != outData.size() )
	{
		outData.clear();
		return FALSE;
	}
	return TRUE;
}

} // namespace

//=============================================================================
// NullVideoStream
//=============================================================================

NullVideoStream::NullVideoStream()
{
}

NullVideoStream::~NullVideoStream()
{
}

void NullVideoStream::attachToPlayer( VideoPlayer *player, VideoStream *nextStream )
{
	m_player = player;
	m_next = nextStream;
}

void NullVideoStream::update( void )
{
}

Bool NullVideoStream::isFrameReady( void )
{
	return TRUE;
}

void NullVideoStream::frameDecompress( void )
{
}

void NullVideoStream::frameRender( VideoBuffer *buffer )
{
	(void)buffer;
}

void NullVideoStream::frameNext( void )
{
}

Int NullVideoStream::frameIndex( void )
{
	return 0;
}

Int NullVideoStream::frameCount( void )
{
	return 1;
}

void NullVideoStream::frameGoto( Int index )
{
	(void)index;
}

Int NullVideoStream::height( void )
{
	return 0;
}

Int NullVideoStream::width( void )
{
	return 0;
}

//=============================================================================
// FFmpegVideoStream
//=============================================================================

FFmpegVideoStream::FFmpegVideoStream()
: m_fmtCtx( NULL ),
  m_codecCtx( NULL ),
  m_avioCtx( NULL ),
  m_packet( NULL ),
  m_frame( NULL ),
  m_ioState( NULL ),
  m_videoStreamIndex( -1 ),
  m_width( 0 ),
  m_height( 0 ),
  m_frameIndex( 0 ),
  m_frameCount( 0 ),
  m_decodedCount( 0 ),
  m_frameDurationMs( 33.333333 ),
  m_nextFrameTimeMs( 0 ),
  m_frameDecoded( FALSE ),
  m_hasValidFrame( FALSE ),
  m_eofReached( FALSE ),
  m_decoderFlushed( FALSE ),
  m_paused( FALSE )
{
}

FFmpegVideoStream::~FFmpegVideoStream()
{
	cleanup();
}

void FFmpegVideoStream::attachToPlayer( VideoPlayer *player, VideoStream *nextStream )
{
	m_player = player;
	m_next = nextStream;
}

void FFmpegVideoStream::cleanup( void )
{
	if ( m_frame != NULL )
	{
		av_frame_free( &m_frame );
	}
	if ( m_packet != NULL )
	{
		av_packet_free( &m_packet );
	}
	if ( m_codecCtx != NULL )
	{
		avcodec_free_context( &m_codecCtx );
	}
	if ( m_fmtCtx != NULL )
	{
		avformat_close_input( &m_fmtCtx );
	}
	if ( m_avioCtx != NULL )
	{
		av_freep( &m_avioCtx->buffer );
		avio_context_free( &m_avioCtx );
	}
	if ( m_ioState != NULL )
	{
		if ( m_ioState->ownsFile && m_ioState->file != NULL )
		{
			m_ioState->file->close();
			m_ioState->file = NULL;
		}
		delete m_ioState;
		m_ioState = NULL;
	}

	m_videoStreamIndex = -1;
	m_width = 0;
	m_height = 0;
	m_frameIndex = 0;
	m_frameCount = 0;
	m_decodedCount = 0;
	m_frameDecoded = FALSE;
	m_hasValidFrame = FALSE;
	m_eofReached = FALSE;
	m_decoderFlushed = FALSE;
}

Bool FFmpegVideoStream::openPath( const char *filePath )
{
	cleanup();
	if ( !filePath || filePath[ 0 ] == '\0' )
		return FALSE;

	if ( avformat_open_input( &m_fmtCtx, filePath, NULL, NULL ) < 0 )
	{
		m_fmtCtx = NULL;
		return FALSE;
	}

	if ( !initDecoder() )
	{
		cleanup();
		return FALSE;
	}
	return TRUE;
}

Bool FFmpegVideoStream::openCustomIO( IOState *ioState )
{
	cleanup();
	if ( !ioState )
		return FALSE;

	m_ioState = ioState;

	auto readPacket = []( void *opaque, uint8_t *buf, int bufSize ) -> int {
		IOState *io = static_cast<IOState *>( opaque );
		if ( !io || bufSize <= 0 )
			return AVERROR_EOF;

		if ( io->isMemory )
		{
			const Int64 totalSize = static_cast<Int64>( io->memoryBuffer.size() );
			if ( io->memoryPos >= totalSize )
				return AVERROR_EOF;
			const Int64 avail = totalSize - io->memoryPos;
			const int toCopy = static_cast<int>( std::min<Int64>( avail, bufSize ) );
			std::memcpy( buf, io->memoryBuffer.data() + io->memoryPos, static_cast<size_t>( toCopy ) );
			io->memoryPos += toCopy;
			return toCopy;
		}

		if ( !io->file )
			return AVERROR_EOF;

		const Int n = io->file->read( buf, bufSize );
		if ( n <= 0 )
			return AVERROR_EOF;
		return n;
	};

	auto seekPacket = []( void *opaque, int64_t offset, int whence ) -> int64_t {
		IOState *io = static_cast<IOState *>( opaque );
		if ( !io )
			return AVERROR( EINVAL );

		if ( io->isMemory )
		{
			const int64_t totalSize = static_cast<int64_t>( io->memoryBuffer.size() );
			if ( whence & AVSEEK_SIZE )
				return totalSize;

			int64_t target = 0;
			switch ( whence & ~AVSEEK_FORCE )
			{
				case SEEK_SET:
					target = offset;
					break;
				case SEEK_CUR:
					target = io->memoryPos + offset;
					break;
				case SEEK_END:
					target = totalSize + offset;
					break;
				default:
					return AVERROR( EINVAL );
			}

			if ( target < 0 || target > totalSize )
				return AVERROR( EINVAL );

			io->memoryPos = target;
			return target;
		}

		if ( !io->file )
			return AVERROR( EINVAL );

		if ( whence & AVSEEK_SIZE )
			return static_cast<int64_t>( io->file->size() );

		File::seekMode mode = File::START;
		switch ( whence & ~AVSEEK_FORCE )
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
				return AVERROR( EINVAL );
		}

		const Int newPos = io->file->seek( static_cast<Int>( offset ), mode );
		if ( newPos < 0 )
			return AVERROR( EINVAL );
		return static_cast<int64_t>( newPos );
	};

	uint8_t *avioBuffer = static_cast<uint8_t *>( av_malloc( kAvioBufferSize ) );
	if ( !avioBuffer )
	{
		cleanup();
		return FALSE;
	}

	m_avioCtx = avio_alloc_context( avioBuffer, kAvioBufferSize, 0, m_ioState,
	                                readPacket, NULL, seekPacket );
	if ( !m_avioCtx )
	{
		av_free( avioBuffer );
		cleanup();
		return FALSE;
	}

	m_fmtCtx = avformat_alloc_context();
	if ( !m_fmtCtx )
	{
		cleanup();
		return FALSE;
	}

	m_fmtCtx->pb = m_avioCtx;
	m_fmtCtx->flags |= AVFMT_FLAG_CUSTOM_IO;

	if ( avformat_open_input( &m_fmtCtx, NULL, NULL, NULL ) < 0 )
	{
		m_fmtCtx = NULL;
		cleanup();
		return FALSE;
	}

	if ( !initDecoder() )
	{
		cleanup();
		return FALSE;
	}
	return TRUE;
}

Bool FFmpegVideoStream::initDecoder( void )
{
	if ( avformat_find_stream_info( m_fmtCtx, NULL ) < 0 )
		return FALSE;

	m_videoStreamIndex = av_find_best_stream( m_fmtCtx, AVMEDIA_TYPE_VIDEO, -1, -1, NULL, 0 );
	if ( m_videoStreamIndex < 0 )
		return FALSE;

	AVStream *stream = m_fmtCtx->streams[ m_videoStreamIndex ];
	const AVCodec *codec = avcodec_find_decoder( stream->codecpar->codec_id );
	if ( !codec )
		return FALSE;

	m_codecCtx = avcodec_alloc_context3( codec );
	if ( !m_codecCtx )
		return FALSE;

	if ( avcodec_parameters_to_context( m_codecCtx, stream->codecpar ) < 0 )
		return FALSE;

	if ( avcodec_open2( m_codecCtx, codec, NULL ) < 0 )
		return FALSE;

	m_packet = av_packet_alloc();
	m_frame = av_frame_alloc();
	if ( !m_packet || !m_frame )
		return FALSE;

	m_width = m_codecCtx->width;
	m_height = m_codecCtx->height;
	if ( m_width <= 0 || m_height <= 0 )
		return FALSE;

	double fps = 30.0;
	if ( stream->avg_frame_rate.num > 0 && stream->avg_frame_rate.den > 0 )
	{
		fps = av_q2d( stream->avg_frame_rate );
	}
	else if ( stream->r_frame_rate.num > 0 && stream->r_frame_rate.den > 0 )
	{
		fps = av_q2d( stream->r_frame_rate );
	}
	if ( fps <= 0.1 || fps > 1000.0 )
		fps = 30.0;
	m_frameDurationMs = 1000.0 / fps;

	Int estimatedFrames = 0;
	if ( stream->nb_frames > 0 )
	{
		estimatedFrames = static_cast<Int>( stream->nb_frames );
	}
	else if ( stream->duration > 0 && stream->time_base.den > 0 )
	{
		const double seconds = static_cast<double>( stream->duration ) * av_q2d( stream->time_base );
		estimatedFrames = static_cast<Int>( std::llround( seconds * fps ) );
	}
	else if ( m_fmtCtx->duration > 0 )
	{
		const double seconds = static_cast<double>( m_fmtCtx->duration ) / static_cast<double>( AV_TIME_BASE );
		estimatedFrames = static_cast<Int>( std::llround( seconds * fps ) );
	}

	m_frameCount = ( estimatedFrames > 0 ) ? estimatedFrames : 1;
	m_frameIndex = 0;
	m_decodedCount = 0;
	m_frameDecoded = FALSE;
	m_hasValidFrame = FALSE;
	m_eofReached = FALSE;
	m_decoderFlushed = FALSE;
	m_nextFrameTimeMs = PlatformGetTimeMs();

	return TRUE;
}

Bool FFmpegVideoStream::decodeNextVideoFrame( void )
{
	if ( !m_fmtCtx || !m_codecCtx || !m_packet || !m_frame )
		return FALSE;

	for ( ;; )
	{
		int ret = avcodec_receive_frame( m_codecCtx, m_frame );
		if ( ret == 0 )
		{
			return TRUE;
		}
		if ( ret == AVERROR_EOF )
		{
			return FALSE;
		}
		if ( ret != AVERROR( EAGAIN ) )
		{
			return FALSE;
		}

		if ( m_decoderFlushed )
		{
			return FALSE;
		}

		bool sentPacket = false;
		while ( !sentPacket )
		{
			ret = av_read_frame( m_fmtCtx, m_packet );
			if ( ret < 0 )
			{
				// End of file: flush decoder to drain any buffered frames.
				m_decoderFlushed = TRUE;
				avcodec_send_packet( m_codecCtx, NULL );
				sentPacket = true;
				break;
			}

			if ( m_packet->stream_index == m_videoStreamIndex )
			{
				const int sendRet = avcodec_send_packet( m_codecCtx, m_packet );
				av_packet_unref( m_packet );
				if ( sendRet < 0 && sendRet != AVERROR( EAGAIN ) )
				{
					return FALSE;
				}
				sentPacket = true;
			}
			else
			{
				av_packet_unref( m_packet );
			}
		}
	}
}

void FFmpegVideoStream::update( void )
{
	// Frame pacing is checked lazily in isFrameReady() via PlatformGetTimeMs().
}

Bool FFmpegVideoStream::isFrameReady( void )
{
	if ( m_paused )
		return FALSE;
	if ( m_eofReached )
		return TRUE;
	if ( m_frameIndex == 0 && !m_frameDecoded )
		return TRUE;

	const UnsignedInt now = PlatformGetTimeMs();
	return static_cast<Int>( now - m_nextFrameTimeMs ) >= 0 ? TRUE : FALSE;
}

void FFmpegVideoStream::frameDecompress( void )
{
	if ( m_frameDecoded || m_eofReached )
		return;

	if ( decodeNextVideoFrame() )
	{
		m_frameDecoded = TRUE;
		m_hasValidFrame = TRUE;
		m_decodedCount++;
		if ( m_frameIndex + 1 > m_frameCount )
		{
			m_frameCount = m_frameIndex + 1;
		}
	}
	else
	{
		m_eofReached = TRUE;
		if ( m_decodedCount > 0 )
		{
			m_frameCount = m_decodedCount;
			if ( m_frameIndex >= m_frameCount )
				m_frameIndex = m_frameCount - 1;
		}
	}
}

Bool FFmpegVideoStream::convertFrameToBuffer( const AVFrame *frame, VideoBuffer *buffer )
{
	if ( !frame || !buffer || frame->width <= 0 || frame->height <= 0 )
		return FALSE;

	void *mem = buffer->lock();
	if ( !mem )
		return FALSE;

	const UnsignedInt xPos = buffer->xPos();
	const UnsignedInt yPos = buffer->yPos();
	const UnsignedInt bufW = buffer->width();
	const UnsignedInt bufH = buffer->height();
	const UnsignedInt pitch = buffer->pitch();

	if ( xPos >= bufW || yPos >= bufH || pitch == 0 )
	{
		buffer->unlock();
		return FALSE;
	}

	const UnsignedInt copyW = std::min<UnsignedInt>( static_cast<UnsignedInt>( frame->width ), bufW - xPos );
	const UnsignedInt copyH = std::min<UnsignedInt>( static_cast<UnsignedInt>( frame->height ), bufH - yPos );

	Bool ok = FALSE;
	switch ( buffer->format() )
	{
		case VideoBuffer::TYPE_X8R8G8B8:
		{
			uint8_t *dstBase = static_cast<uint8_t *>( mem ) +
			                   static_cast<size_t>( yPos ) * pitch +
			                   static_cast<size_t>( xPos ) * 4u;
			ok = dispatchSourceFormat( frame, dstBase, pitch, copyW, copyH, 4u, writePixelX8R8G8B8 );
			break;
		}
		case VideoBuffer::TYPE_R8G8B8:
		{
			uint8_t *dstBase = static_cast<uint8_t *>( mem ) +
			                   static_cast<size_t>( yPos ) * pitch +
			                   static_cast<size_t>( xPos ) * 3u;
			ok = dispatchSourceFormat( frame, dstBase, pitch, copyW, copyH, 3u, writePixelR8G8B8 );
			break;
		}
		case VideoBuffer::TYPE_R5G6B5:
		{
			uint8_t *dstBase = static_cast<uint8_t *>( mem ) +
			                   static_cast<size_t>( yPos ) * pitch +
			                   static_cast<size_t>( xPos ) * 2u;
			ok = dispatchSourceFormat( frame, dstBase, pitch, copyW, copyH, 2u, writePixelR5G6B5 );
			break;
		}
		case VideoBuffer::TYPE_X1R5G5B5:
		{
			uint8_t *dstBase = static_cast<uint8_t *>( mem ) +
			                   static_cast<size_t>( yPos ) * pitch +
			                   static_cast<size_t>( xPos ) * 2u;
			ok = dispatchSourceFormat( frame, dstBase, pitch, copyW, copyH, 2u, writePixelX1R5G5B5 );
			break;
		}
		default:
			ok = FALSE;
			break;
	}

	buffer->unlock();
	return ok;
}

void FFmpegVideoStream::frameRender( VideoBuffer *buffer )
{
	if ( !buffer )
		return;

	if ( !m_frameDecoded && !m_eofReached )
	{
		frameDecompress();
	}

	if ( m_hasValidFrame && m_frame )
	{
		convertFrameToBuffer( m_frame, buffer );
	}
}

void FFmpegVideoStream::frameNext( void )
{
	if ( m_frameCount > 0 && m_frameIndex + 1 >= m_frameCount )
	{
		// Wrap to frame 0 just like BinkNextFrame() so looping / WindowVideoManager works.
		frameGoto( 0 );
		return;
	}

	// Ensure current frame is consumed before moving to the next frame.
	if ( !m_frameDecoded && !m_eofReached )
	{
		frameDecompress();
	}

	if ( m_eofReached )
	{
		frameGoto( 0 );
		return;
	}

	m_frameIndex++;
	m_frameDecoded = FALSE;
	m_nextFrameTimeMs = PlatformGetTimeMs() + static_cast<UnsignedInt>( m_frameDurationMs );
}

Int FFmpegVideoStream::frameIndex( void )
{
	return m_frameIndex;
}

Int FFmpegVideoStream::frameCount( void )
{
	return m_frameCount;
}

void FFmpegVideoStream::frameGoto( Int index )
{
	if ( !m_fmtCtx || !m_codecCtx || m_videoStreamIndex < 0 )
		return;

	if ( index < 0 )
		index = 0;
	if ( m_frameCount > 0 && index >= m_frameCount )
		index = m_frameCount - 1;

	av_seek_frame( m_fmtCtx, m_videoStreamIndex, 0, AVSEEK_FLAG_BACKWARD );
	avcodec_flush_buffers( m_codecCtx );

	m_frameIndex = 0;
	m_decodedCount = 0;
	m_frameDecoded = FALSE;
	m_eofReached = FALSE;
	m_decoderFlushed = FALSE;

	// Step forward to the exact requested frame index so frameDecompress() yields it.
	for ( Int i = 0; i < index; ++i )
	{
		if ( !decodeNextVideoFrame() )
		{
			m_eofReached = TRUE;
			if ( m_decodedCount > 0 )
				m_frameCount = m_decodedCount;
			m_frameIndex = ( m_frameCount > 0 ) ? ( m_frameCount - 1 ) : 0;
			m_nextFrameTimeMs = PlatformGetTimeMs();
			return;
		}
		m_decodedCount++;
		m_hasValidFrame = TRUE;
	}

	m_frameIndex = index;
	m_nextFrameTimeMs = PlatformGetTimeMs();
}

Int FFmpegVideoStream::height( void )
{
	return m_height;
}

Int FFmpegVideoStream::width( void )
{
	return m_width;
}

//=============================================================================
// FFmpegVideoPlayer
//=============================================================================

FFmpegVideoPlayer::FFmpegVideoPlayer()
: m_hasAudioProvider( FALSE ),
  m_useNullFallback( TRUE )
{
}

FFmpegVideoPlayer::~FFmpegVideoPlayer()
{
	deinit();
}

void FFmpegVideoPlayer::init( void )
{
	if ( TheFileSystem != NULL )
	{
		VideoPlayer::init();
	}
}

void FFmpegVideoPlayer::deinit( void )
{
	closeAllStreams();
	VideoPlayer::deinit();
}

void FFmpegVideoPlayer::reset( void )
{
	VideoPlayer::reset();
}

void FFmpegVideoPlayer::update( void )
{
	VideoPlayer::update();
}

void FFmpegVideoPlayer::loseFocus( void )
{
	VideoPlayer::loseFocus();
}

void FFmpegVideoPlayer::regainFocus( void )
{
	VideoPlayer::regainFocus();
}

void FFmpegVideoPlayer::notifyVideoPlayerOfNewProvider( Bool nowHasValid )
{
	m_hasAudioProvider = nowHasValid;
}

VideoStreamInterface* FFmpegVideoPlayer::createNullStream( void )
{
	NullVideoStream *stream = NEW NullVideoStream;
	if ( stream )
	{
		stream->attachToPlayer( this, m_firstStream );
		m_firstStream = stream;
	}
	return stream;
}

VideoStreamInterface* FFmpegVideoPlayer::openFromFile( File *file, Bool loadToMemory, Bool takeOwnership )
{
	if ( !file )
		return NULL;

	FFmpegVideoStream::IOState *ioState = new FFmpegVideoStream::IOState();
	if ( loadToMemory )
	{
		const Int fileSize = file->size();
		if ( fileSize <= 0 )
		{
			if ( takeOwnership )
				file->close();
			delete ioState;
			return NULL;
		}
		file->seek( 0, File::START );
		ioState->memoryBuffer.resize( static_cast<size_t>( fileSize ) );
		const Int nRead = file->read( ioState->memoryBuffer.data(), fileSize );
		if ( takeOwnership )
			file->close();
		if ( nRead <= 0 )
		{
			delete ioState;
			return NULL;
		}
		ioState->memoryBuffer.resize( static_cast<size_t>( nRead ) );
		ioState->memoryPos = 0;
		ioState->isMemory = TRUE;
	}
	else
	{
		ioState->file = file;
		ioState->ownsFile = takeOwnership;
		ioState->isMemory = FALSE;
	}

	FFmpegVideoStream *stream = NEW FFmpegVideoStream;
	if ( !stream )
	{
		if ( ioState->ownsFile && ioState->file )
			ioState->file->close();
		delete ioState;
		return NULL;
	}

	if ( !stream->openCustomIO( ioState ) )
	{
		delete stream;
		return NULL;
	}

	stream->attachToPlayer( this, m_firstStream );
	m_firstStream = stream;
	return stream;
}

VideoStreamInterface* FFmpegVideoPlayer::openFile( const char *filePath, Bool loadToMemory )
{
	if ( !filePath || filePath[ 0 ] == '\0' )
		return NULL;

	const std::string normalized = normalizePathSlashes( filePath );

	if ( loadToMemory )
	{
		FFmpegVideoStream::IOState *ioState = new FFmpegVideoStream::IOState();
		if ( !readWholeOSFile( normalized.c_str(), ioState->memoryBuffer ) )
		{
			delete ioState;
			return NULL;
		}
		ioState->memoryPos = 0;
		ioState->isMemory = TRUE;

		FFmpegVideoStream *stream = NEW FFmpegVideoStream;
		if ( !stream )
		{
			delete ioState;
			return NULL;
		}

		if ( !stream->openCustomIO( ioState ) )
		{
			delete stream;
			return NULL;
		}

		stream->attachToPlayer( this, m_firstStream );
		m_firstStream = stream;
		return stream;
	}

	FFmpegVideoStream *stream = NEW FFmpegVideoStream;
	if ( !stream )
		return NULL;

	if ( !stream->openPath( normalized.c_str() ) )
	{
		delete stream;
		return NULL;
	}

	stream->attachToPlayer( this, m_firstStream );
	m_firstStream = stream;
	return stream;
}

VideoStreamInterface* FFmpegVideoPlayer::tryOpenCandidatePath( const char *path, Bool loadToMemory )
{
	if ( !path || path[ 0 ] == '\0' )
		return NULL;

	// First try engine FileSystem (supports both loose files and .big archives).
	if ( TheFileSystem != NULL )
	{
		File *file = TheFileSystem->openFile( path, File::READ | File::BINARY | File::STREAMING );
		if ( file != NULL )
		{
			VideoStreamInterface *stream = openFromFile( file, loadToMemory, TRUE );
			if ( stream != NULL )
				return stream;
		}
	}

	// Fallback to opening directly from the POSIX filesystem.
	return openFile( path, loadToMemory );
}

VideoStreamInterface* FFmpegVideoPlayer::openInternal( AsciiString movieTitle, Bool loadToMemory )
{
	std::vector<std::string> candidates;
	const Video *pVideo = getVideo( movieTitle );

	if ( pVideo != NULL )
	{
		const std::string fileName = normalizePathSlashes( pVideo->m_filename.str() );

		if ( TheGlobalData != NULL && TheGlobalData->m_modDir.isNotEmpty() )
		{
			const std::string modDir = normalizePathSlashes( TheGlobalData->m_modDir.str() );
			candidates.push_back( modDir + "Data/Movies/" + fileName + ".bik" );
			candidates.push_back( modDir + "Data/Movies/" + fileName );
		}

		const AsciiString lang = GetRegistryLanguage();
		if ( lang.isNotEmpty() )
		{
			candidates.push_back( std::string( "Data/" ) + lang.str() + "/Movies/" + fileName + ".bik" );
			candidates.push_back( std::string( "Data/" ) + lang.str() + "/Movies/" + fileName );
		}

		candidates.push_back( std::string( "Data/Movies/" ) + fileName + ".bik" );
		candidates.push_back( std::string( "Data/Movies/" ) + fileName );
		candidates.push_back( fileName );
	}
	else if ( movieTitle.isNotEmpty() )
	{
		const std::string raw = normalizePathSlashes( movieTitle.str() );
		candidates.push_back( raw );
		candidates.push_back( std::string( "Data/Movies/" ) + raw + ".bik" );
	}

	for ( const std::string &candidate : candidates )
	{
		VideoStreamInterface *stream = tryOpenCandidatePath( candidate.c_str(), loadToMemory );
		if ( stream != NULL )
			return stream;
	}

	if ( m_useNullFallback )
	{
		return createNullStream();
	}

	return NULL;
}

VideoStreamInterface* FFmpegVideoPlayer::open( AsciiString movieTitle )
{
	return openInternal( movieTitle, FALSE );
}

VideoStreamInterface* FFmpegVideoPlayer::load( AsciiString movieTitle )
{
	return openInternal( movieTitle, TRUE );
}

VideoStreamInterface* FFmpegVideoPlayer::openToMemory( AsciiString movieTitle )
{
	return openInternal( movieTitle, TRUE );
}

VideoPlayerInterface* CreateFFmpegVideoPlayer( void )
{
	return NEW FFmpegVideoPlayer;
}
