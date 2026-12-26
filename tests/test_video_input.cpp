// Standalone unit tests for FFmpegVideoPlayer, SDLKeyboard, SDLMouse, and LinuxMainRuntime.
#include "PreRTS.h"
#include "Common/FileSystem.h"
#include "Common/INI.h"
#include "Common/LocalFile.h"
#include "Common/LocalFileSystem.h"
#include "Common/NameKeyGenerator.h"
#include "GameClient/KeyDefs.h"
#include "GameClient/Keyboard.h"
#include "GameClient/Mouse.h"
#include "GameClient/Shadow.h"
#include "GameClient/VideoPlayer.h"
#include "LinuxDevice/GameClient/SDLKeyboard.h"
#include "LinuxDevice/GameClient/SDLMouse.h"
#include "LinuxMain.h"
#include "VideoDevice/FFmpeg/FFmpegVideoPlayer.h"

#define TEST_ASSERT(expr) do { \
    if (!(expr)) { \
        std::fprintf(stderr, "TEST_ASSERT failed at %s:%d: %s\n", __FILE__, __LINE__, #expr); \
        std::abort(); \
    } \
} while (false)
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <unistd.h>
#include <vector>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/frame.h>
#include <libavutil/imgutils.h>
#include <libavutil/pixfmt.h>
}

// Globals normally defined in Main/WinMain.cpp or LinuxMain.cpp entry
const Char *g_strFile = "/tmp/cnc-zh-nonexistent-video-test.str";
const Char *g_csfFile = "/tmp/cnc-zh-nonexistent-video-test.csf";

// Minimal Phase-5 W3D/GameSpy symbol stubs pulled transitively by INI::theTypeTable
ProjectedShadowManager *TheProjectedShadowManager = NULL;
extern const StaticNameKey TheKey_InitialCameraPosition;
const StaticNameKey TheKey_InitialCameraPosition( "InitialCameraPosition" );
void addIcon( const Coord3D *, Real, Int, RGBColor ) {}

// Bounded memory pools for standalone test executable
void userMemoryManagerGetDmaParms( Int *count, const PoolInitRec **parms )
{
	static const PoolInitRec pools[] = {
		{ "test16", 16, 64, 32 },
		{ "test64", 64, 64, 32 },
		{ "test256", 256, 64, 32 },
		{ "test1024", 1024, 64, 32 }
	};
	*count = 4;
	*parms = pools;
}
void userMemoryManagerInitPools() {}
void userMemoryAdjustPoolSize( const char *, Int &initial, Int &overflow )
{
	if ( initial <= 0 ) initial = 16;
	if ( overflow <= 0 ) overflow = 16;
}

class TestLocalFile : public LocalFile
{
	MEMORY_POOL_GLUE_WITH_EXPLICIT_CREATE( TestLocalFile, "TestLocalFile", 8, 8 )
};
TestLocalFile::~TestLocalFile() = default;

class TestLocalFileSystem : public LocalFileSystem
{
public:
	void init() override {}
	void reset() override {}
	void update() override {}
	File *openFile( const Char *filename, Int access ) override
	{
		TestLocalFile *file = newInstance( TestLocalFile );
		if ( !file->open( filename, access ) )
		{
			file->deleteInstance();
			return NULL;
		}
		file->deleteOnClose();
		return file;
	}
	Bool doesFileExist( const Char *filename ) const override
	{
		return ( filename && access( filename, F_OK ) == 0 ) ? TRUE : FALSE;
	}
	void getFileListInDirectory( const AsciiString &, const AsciiString &, const AsciiString &,
	                             FilenameList &, Bool ) const override {}
	Bool getFileInfo( const AsciiString &, FileInfo * ) const override { return FALSE; }
	Bool createDirectory( AsciiString ) override { return FALSE; }
};

class MemoryVideoBuffer : public VideoBuffer
{
public:
	explicit MemoryVideoBuffer( Type format )
	: VideoBuffer( format ),
	  m_locked( FALSE )
	{
	}

	~MemoryVideoBuffer() override
	{
		free();
	}

	Bool allocate( UnsignedInt width, UnsignedInt height ) override
	{
		free();
		if ( width == 0 || height == 0 )
			return FALSE;

		UnsignedInt bpp = 0;
		switch ( m_format )
		{
			case TYPE_X8R8G8B8: bpp = 4; break;
			case TYPE_R8G8B8:   bpp = 3; break;
			case TYPE_R5G6B5:   bpp = 2; break;
			case TYPE_X1R5G5B5: bpp = 2; break;
			default:            return FALSE;
		}

		m_width = width;
		m_height = height;
		m_textureWidth = width;
		m_textureHeight = height;
		m_pitch = width * bpp;
		m_pixels.assign( static_cast<size_t>( m_pitch ) * height, 0 );
		return TRUE;
	}

	void free( void ) override
	{
		m_pixels.clear();
		m_pitch = 0;
		m_locked = FALSE;
		VideoBuffer::free();
	}

	void *lock( void ) override
	{
		if ( m_pixels.empty() )
			return NULL;
		m_locked = TRUE;
		return m_pixels.data();
	}

	void unlock( void ) override
	{
		m_locked = FALSE;
	}

	Bool valid( void ) override
	{
		return m_pixels.empty() ? FALSE : TRUE;
	}

	const uint8_t *data( void ) const { return m_pixels.data(); }
	Bool isLocked( void ) const { return m_locked; }

private:
	std::vector<uint8_t>	m_pixels;
	Bool					m_locked;
};

namespace {

// Mux a genuine 32x32, 3-frame lossless YUV420P rawvideo AVI file via FFmpeg:
//   Frame 0: BT.601 Red   (Y=81,  U=90,  V=240)
//   Frame 1: BT.601 Green (Y=145, U=54,  V=34)
//   Frame 2: BT.601 Blue  (Y=41,  U=240, V=110)
void createSyntheticYuv420pAvi( const char *outputPath )
{
	constexpr int kW = 32;
	constexpr int kH = 32;
	constexpr int kFrames = 3;
	const uint8_t colors[ kFrames ][ 3 ] = {
		{ 81, 90, 240 },   // Red
		{ 145, 54, 34 },   // Green
		{ 41, 240, 110 },  // Blue
	};

	AVFormatContext *fmtCtx = NULL;
	int ret = avformat_alloc_output_context2( &fmtCtx, NULL, "avi", outputPath );
	TEST_ASSERT( ret >= 0 && fmtCtx != NULL );

	const AVCodec *codec = avcodec_find_encoder( AV_CODEC_ID_RAWVIDEO );
	TEST_ASSERT( codec != NULL );

	AVStream *stream = avformat_new_stream( fmtCtx, NULL );
	TEST_ASSERT( stream != NULL );

	AVCodecContext *codecCtx = avcodec_alloc_context3( codec );
	TEST_ASSERT( codecCtx != NULL );
	codecCtx->codec_id = AV_CODEC_ID_RAWVIDEO;
	codecCtx->codec_type = AVMEDIA_TYPE_VIDEO;
	codecCtx->width = kW;
	codecCtx->height = kH;
	codecCtx->pix_fmt = AV_PIX_FMT_YUV420P;
	codecCtx->time_base = AVRational{ 1, 30 };
	codecCtx->framerate = AVRational{ 30, 1 };
	codecCtx->color_range = AVCOL_RANGE_MPEG;

	ret = avcodec_open2( codecCtx, codec, NULL );
	TEST_ASSERT( ret >= 0 );

	ret = avcodec_parameters_from_context( stream->codecpar, codecCtx );
	TEST_ASSERT( ret >= 0 );
	stream->time_base = codecCtx->time_base;
	stream->avg_frame_rate = codecCtx->framerate;

	ret = avio_open( &fmtCtx->pb, outputPath, AVIO_FLAG_WRITE );
	TEST_ASSERT( ret >= 0 );

	ret = avformat_write_header( fmtCtx, NULL );
	TEST_ASSERT( ret >= 0 );

	AVFrame *frame = av_frame_alloc();
	AVPacket *pkt = av_packet_alloc();
	TEST_ASSERT( frame != NULL && pkt != NULL );

	frame->format = codecCtx->pix_fmt;
	frame->width = kW;
	frame->height = kH;
	frame->color_range = AVCOL_RANGE_MPEG;
	ret = av_frame_get_buffer( frame, 1 );
	TEST_ASSERT( ret >= 0 );

	for ( int f = 0; f < kFrames; ++f )
	{
		ret = av_frame_make_writable( frame );
		TEST_ASSERT( ret >= 0 );

		for ( int y = 0; y < kH; ++y )
			std::memset( frame->data[ 0 ] + y * frame->linesize[ 0 ], colors[ f ][ 0 ], kW );
		for ( int y = 0; y < kH / 2; ++y )
		{
			std::memset( frame->data[ 1 ] + y * frame->linesize[ 1 ], colors[ f ][ 1 ], kW / 2 );
			std::memset( frame->data[ 2 ] + y * frame->linesize[ 2 ], colors[ f ][ 2 ], kW / 2 );
		}

		frame->pts = f;
		ret = avcodec_send_frame( codecCtx, frame );
		TEST_ASSERT( ret >= 0 );

		while ( ( ret = avcodec_receive_packet( codecCtx, pkt ) ) == 0 )
		{
			av_packet_rescale_ts( pkt, codecCtx->time_base, stream->time_base );
			pkt->stream_index = stream->index;
			ret = av_interleaved_write_frame( fmtCtx, pkt );
			TEST_ASSERT( ret >= 0 );
			av_packet_unref( pkt );
		}
		TEST_ASSERT( ret == AVERROR( EAGAIN ) || ret == AVERROR_EOF );
	}

	avcodec_send_frame( codecCtx, NULL );
	while ( avcodec_receive_packet( codecCtx, pkt ) == 0 )
	{
		av_packet_rescale_ts( pkt, codecCtx->time_base, stream->time_base );
		pkt->stream_index = stream->index;
		ret = av_interleaved_write_frame( fmtCtx, pkt );
		TEST_ASSERT( ret >= 0 );
		av_packet_unref( pkt );
	}

	ret = av_write_trailer( fmtCtx );
	TEST_ASSERT( ret >= 0 );

	av_packet_free( &pkt );
	av_frame_free( &frame );
	avcodec_free_context( &codecCtx );
	avio_closep( &fmtCtx->pb );
	avformat_free_context( fmtCtx );
}

void unpackX8R8G8B8( MemoryVideoBuffer &buf, UnsignedInt x, UnsignedInt y,
                     uint8_t &r, uint8_t &g, uint8_t &b, uint8_t &a )
{
	const uint8_t *ptr = buf.data() + static_cast<size_t>( y ) * buf.pitch() + x * 4u;
	uint32_t px = 0;
	std::memcpy( &px, ptr, sizeof( px ) );
	a = static_cast<uint8_t>( ( px >> 24 ) & 0xFFu );
	r = static_cast<uint8_t>( ( px >> 16 ) & 0xFFu );
	g = static_cast<uint8_t>( ( px >> 8 ) & 0xFFu );
	b = static_cast<uint8_t>( px & 0xFFu );
}

void unpackR5G6B5( MemoryVideoBuffer &buf, UnsignedInt x, UnsignedInt y,
                   uint8_t &r5, uint8_t &g6, uint8_t &b5 )
{
	const uint8_t *ptr = buf.data() + static_cast<size_t>( y ) * buf.pitch() + x * 2u;
	uint16_t px = 0;
	std::memcpy( &px, ptr, sizeof( px ) );
	r5 = static_cast<uint8_t>( ( px >> 11 ) & 0x1Fu );
	g6 = static_cast<uint8_t>( ( px >> 5 ) & 0x3Fu );
	b5 = static_cast<uint8_t>( px & 0x1Fu );
}

void testFFmpegVideoPlayer()
{
	char tmpPath[] = "/tmp/zh-test-video-XXXXXX";
	int fd = mkstemp( tmpPath );
	TEST_ASSERT( fd >= 0 );
	close( fd );
	std::string aviPath = std::string( tmpPath ) + ".avi";
	unlink( tmpPath );

	createSyntheticYuv420pAvi( aviPath.c_str() );

	VideoPlayerInterface *playerIface = CreateFFmpegVideoPlayer();
	TEST_ASSERT( playerIface != NULL );
	FFmpegVideoPlayer *player = dynamic_cast<FFmpegVideoPlayer *>( playerIface );
	TEST_ASSERT( player != NULL );

	player->init();
	player->notifyVideoPlayerOfNewProvider( TRUE );
	TEST_ASSERT( player->hasAudioProvider() == TRUE );
	player->notifyVideoPlayerOfNewProvider( FALSE );
	TEST_ASSERT( player->hasAudioProvider() == FALSE );

	// Register synthetic movie entry
	Video vid;
	vid.m_internalName = "SyntheticTest";
	vid.m_filename = aviPath.c_str();
	player->addVideo( &vid );
	TEST_ASSERT( player->getNumVideos() == 1 );

	// 1. Open from OS path and verify decoding + YUV420P->RGB pixel conversion
	{
		VideoStreamInterface *stream = player->open( AsciiString( "SyntheticTest" ) );
		TEST_ASSERT( stream != NULL );
		TEST_ASSERT( dynamic_cast<FFmpegVideoStream *>( stream ) != NULL );
		TEST_ASSERT( stream->width() == 32 );
		TEST_ASSERT( stream->height() == 32 );
		TEST_ASSERT( stream->frameCount() == 3 );
		TEST_ASSERT( stream->frameIndex() == 0 );
		TEST_ASSERT( stream->isFrameReady() == TRUE );

		MemoryVideoBuffer buf32( VideoBuffer::TYPE_X8R8G8B8 );
		MemoryVideoBuffer buf565( VideoBuffer::TYPE_R5G6B5 );
		MemoryVideoBuffer buf24( VideoBuffer::TYPE_R8G8B8 );
		MemoryVideoBuffer buf555( VideoBuffer::TYPE_X1R5G5B5 );
		TEST_ASSERT( buf32.allocate( 32, 32 ) == TRUE );
		TEST_ASSERT( buf565.allocate( 32, 32 ) == TRUE );
		TEST_ASSERT( buf24.allocate( 32, 32 ) == TRUE );
		TEST_ASSERT( buf555.allocate( 32, 32 ) == TRUE );

		// Frame 0: Red
		stream->frameDecompress();
		stream->frameRender( &buf32 );
		stream->frameRender( &buf565 );
		stream->frameRender( &buf24 );
		stream->frameRender( &buf555 );
		TEST_ASSERT( buf32.isLocked() == FALSE );
		TEST_ASSERT( buf565.isLocked() == FALSE );

		uint8_t r = 0, g = 0, b = 0, a = 0;
		unpackX8R8G8B8( buf32, 16, 16, r, g, b, a );
		TEST_ASSERT( a == 0xFF );
		TEST_ASSERT( r >= 240 && g <= 15 && b <= 15 );

		uint8_t r5 = 0, g6 = 0, b5 = 0;
		unpackR5G6B5( buf565, 16, 16, r5, g6, b5 );
		TEST_ASSERT( r5 >= 29 && g6 <= 3 && b5 <= 3 );

		// Check R8G8B8 (BGR order in memory)
		const uint8_t *px24 = buf24.data() + 16 * buf24.pitch() + 16 * 3;
		TEST_ASSERT( px24[ 2 ] >= 240 && px24[ 1 ] <= 15 && px24[ 0 ] <= 15 );

		// Check X1R5G5B5
		uint16_t px555 = 0;
		std::memcpy( &px555, buf555.data() + 16 * buf555.pitch() + 16 * 2, sizeof( px555 ) );
		TEST_ASSERT( ( ( px555 >> 10 ) & 0x1Fu ) >= 29 );
		TEST_ASSERT( ( ( px555 >> 5 ) & 0x1Fu ) <= 2 );
		TEST_ASSERT( ( px555 & 0x1Fu ) <= 2 );

		// Frame 1: Green
		stream->frameNext();
		TEST_ASSERT( stream->frameIndex() == 1 );
		stream->frameDecompress();
		stream->frameRender( &buf32 );
		unpackX8R8G8B8( buf32, 10, 20, r, g, b, a );
		TEST_ASSERT( g >= 240 && r <= 15 && b <= 15 );

		// Frame 2: Blue
		stream->frameNext();
		TEST_ASSERT( stream->frameIndex() == 2 );
		stream->frameDecompress();
		stream->frameRender( &buf32 );
		stream->frameRender( &buf565 );
		unpackX8R8G8B8( buf32, 5, 5, r, g, b, a );
		TEST_ASSERT( b >= 240 && r <= 15 && g <= 15 );
		unpackR5G6B5( buf565, 5, 5, r5, g6, b5 );
		TEST_ASSERT( b5 >= 29 && r5 <= 3 && g6 <= 3 );

		// Seek back to Frame 0 via frameGoto
		stream->frameGoto( 0 );
		TEST_ASSERT( stream->frameIndex() == 0 );
		stream->frameDecompress();
		stream->frameRender( &buf32 );
		unpackX8R8G8B8( buf32, 0, 0, r, g, b, a );
		TEST_ASSERT( r >= 240 && g <= 15 && b <= 15 );

		stream->close();
		TEST_ASSERT( player->firstStream() == NULL );
	}

	// 2. Open via engine File* (custom AVIOContext path, as used for .big archives)
	{
		TestLocalFileSystem localFS;
		FileSystem fs;
		TheLocalFileSystem = &localFS;
		TheFileSystem = &fs;

		VideoStreamInterface *stream = player->open( AsciiString( "SyntheticTest" ) );
		TEST_ASSERT( stream != NULL );
		TEST_ASSERT( dynamic_cast<FFmpegVideoStream *>( stream ) != NULL );
		TEST_ASSERT( stream->width() == 32 && stream->height() == 32 );
		MemoryVideoBuffer buf32( VideoBuffer::TYPE_X8R8G8B8 );
		TEST_ASSERT( buf32.allocate( 32, 32 ) == TRUE );
		stream->frameDecompress();
		stream->frameRender( &buf32 );
		uint8_t r = 0, g = 0, b = 0, a = 0;
		unpackX8R8G8B8( buf32, 8, 8, r, g, b, a );
		TEST_ASSERT( r >= 240 && g <= 15 && b <= 15 );
		stream->close();

		// Also test load() / openToMemory()
		VideoStreamInterface *memStream = player->openToMemory( AsciiString( "SyntheticTest" ) );
		TEST_ASSERT( memStream != NULL );
		TEST_ASSERT( dynamic_cast<FFmpegVideoStream *>( memStream ) != NULL );
		memStream->frameGoto( 2 );
		memStream->frameDecompress();
		memStream->frameRender( &buf32 );
		unpackX8R8G8B8( buf32, 8, 8, r, g, b, a );
		TEST_ASSERT( b >= 240 && r <= 15 && g <= 15 );
		memStream->close();

		TheFileSystem = NULL;
		TheLocalFileSystem = NULL;
	}

	// 3. Graceful NullVideoStream fallback for missing video file
	{
		VideoStreamInterface *missing = player->open( AsciiString( "/tmp/definitely-missing-cnc-movie.bik" ) );
		TEST_ASSERT( missing != NULL );
		TEST_ASSERT( dynamic_cast<NullVideoStream *>( missing ) != NULL );
		TEST_ASSERT( missing->width() == 0 );
		TEST_ASSERT( missing->height() == 0 );
		TEST_ASSERT( missing->frameIndex() == 0 );
		TEST_ASSERT( missing->frameCount() == 1 );
		TEST_ASSERT( missing->isFrameReady() == TRUE );
		missing->frameDecompress();
		missing->frameRender( NULL );
		missing->frameNext();
		TEST_ASSERT( missing->frameIndex() == 0 );
		missing->close();
		TEST_ASSERT( player->firstStream() == NULL );
	}

	player->deinit();
	delete player;
	unlink( aviPath.c_str() );
}

void testSDLKeyboard()
{
	// Verify USB HID / SDL scancode -> KeyDefs.h lookup table
	TEST_ASSERT( SDLKeyboard::translateSDLScancode( 4 ) == KEY_A );
	TEST_ASSERT( SDLKeyboard::translateSDLScancode( 29 ) == KEY_Z );
	TEST_ASSERT( SDLKeyboard::translateSDLScancode( 30 ) == KEY_1 );
	TEST_ASSERT( SDLKeyboard::translateSDLScancode( 39 ) == KEY_0 );
	TEST_ASSERT( SDLKeyboard::translateSDLScancode( 40 ) == KEY_ENTER );
	TEST_ASSERT( SDLKeyboard::translateSDLScancode( 41 ) == KEY_ESC );
	TEST_ASSERT( SDLKeyboard::translateSDLScancode( 44 ) == KEY_SPACE );
	TEST_ASSERT( SDLKeyboard::translateSDLScancode( 58 ) == KEY_F1 );
	TEST_ASSERT( SDLKeyboard::translateSDLScancode( 69 ) == KEY_F12 );
	TEST_ASSERT( SDLKeyboard::translateSDLScancode( 82 ) == KEY_UP );
	TEST_ASSERT( SDLKeyboard::translateSDLScancode( 224 ) == KEY_LCTRL );
	TEST_ASSERT( SDLKeyboard::translateSDLScancode( 225 ) == KEY_LSHIFT );
	TEST_ASSERT( SDLKeyboard::translateSDLScancode( 226 ) == KEY_LALT );
	TEST_ASSERT( SDLKeyboard::translateSDLScancode( 228 ) == KEY_RCTRL );
	TEST_ASSERT( SDLKeyboard::translateSDLScancode( 229 ) == KEY_RSHIFT );
	TEST_ASSERT( SDLKeyboard::translateSDLScancode( 230 ) == KEY_RALT );
	TEST_ASSERT( SDLKeyboard::translateSDLScancode( -1 ) == KEY_NONE );
	TEST_ASSERT( SDLKeyboard::translateSDLScancode( 999 ) == KEY_NONE );

	SDLKeyboard kbd;
	kbd.init();

	// Direct getKey() polling
	kbd.pushKeyEvent( KEY_W, TRUE );
	kbd.pushKeyEvent( KEY_W, FALSE );

	KeyboardIO io1;
	kbd.getKey( &io1 );
	TEST_ASSERT( io1.key == KEY_W );
	TEST_ASSERT( ( io1.state & KEY_STATE_DOWN ) != 0 );
	TEST_ASSERT( io1.status == KeyboardIO::STATUS_UNUSED );
	TEST_ASSERT( io1.sequence > 0 );

	KeyboardIO io2;
	kbd.getKey( &io2 );
	TEST_ASSERT( io2.key == KEY_W );
	TEST_ASSERT( ( io2.state & KEY_STATE_UP ) != 0 );
	TEST_ASSERT( io2.sequence > io1.sequence );

	KeyboardIO ioEmpty;
	kbd.getKey( &ioEmpty );
	TEST_ASSERT( ioEmpty.key == KEY_NONE );

	// Full Keyboard::update() with modifier handling
	kbd.pushKeyEvent( KEY_LSHIFT, TRUE );
	kbd.pushKeyEvent( KEY_A, TRUE );
	kbd.update();

	TEST_ASSERT( kbd.isShift() == TRUE );
	TEST_ASSERT( ( kbd.getModifierFlags() & KEY_STATE_LSHIFT ) != 0 );
	KeyboardIO *first = kbd.getFirstKey();
	TEST_ASSERT( first[ 0 ].key == KEY_LSHIFT );
	TEST_ASSERT( ( first[ 0 ].state & KEY_STATE_DOWN ) != 0 );
	TEST_ASSERT( first[ 1 ].key == KEY_A );
	TEST_ASSERT( ( first[ 1 ].state & KEY_STATE_DOWN ) != 0 );
	TEST_ASSERT( ( first[ 1 ].state & KEY_STATE_LSHIFT ) != 0 );
	TEST_ASSERT( first[ 2 ].key == KEY_NONE );

	// Release modifier and key
	kbd.pushKeyEvent( KEY_A, FALSE );
	kbd.pushKeyEvent( KEY_LSHIFT, FALSE );
	kbd.update();

	TEST_ASSERT( kbd.isShift() == FALSE );
	first = kbd.getFirstKey();
	TEST_ASSERT( first[ 0 ].key == KEY_A );
	TEST_ASSERT( ( first[ 0 ].state & KEY_STATE_UP ) != 0 );
	TEST_ASSERT( first[ 1 ].key == KEY_LSHIFT );
	TEST_ASSERT( ( first[ 1 ].state & KEY_STATE_UP ) != 0 );
	TEST_ASSERT( first[ 2 ].key == KEY_NONE );

	// Caps lock toggle
	TEST_ASSERT( kbd.getCapsState() == FALSE );
	kbd.pushKeyEvent( KEY_CAPS, TRUE );
	kbd.update();
	TEST_ASSERT( kbd.getCapsState() == TRUE );

	// Focus loss resets key state
	kbd.pushKeyEvent( KEY_LCTRL, TRUE );
	kbd.update();
	TEST_ASSERT( kbd.isCtrl() == TRUE );
	kbd.pushFocusLost();
	kbd.update();
	TEST_ASSERT( kbd.isCtrl() == FALSE );
}

void testSDLMouse()
{
	SDLMouse mouse;
	mouse.init();
	mouse.setMouseLimits( 0, 0, 639, 479 );

	// Bounds clamping
	mouse.pushMouseMove( -50, 999, 100 );
	mouse.update();
	TEST_ASSERT( mouse.getMouseStatus()->pos.x == 0 );
	TEST_ASSERT( mouse.getMouseStatus()->pos.y == 479 );

	mouse.pushMouseMove( 320, 240, 110 );
	mouse.update();
	TEST_ASSERT( mouse.getMouseStatus()->pos.x == 320 );
	TEST_ASSERT( mouse.getMouseStatus()->pos.y == 240 );

	// Button down -> up -> double-click within threshold
	mouse.setDoubleClickTimeMs( 400 );
	mouse.pushMouseButton( SDLMouse::BUTTON_LEFT, TRUE, 1000 );
	mouse.update();
	TEST_ASSERT( mouse.getMouseStatus()->leftState == MBS_Down );

	mouse.pushMouseButton( SDLMouse::BUTTON_LEFT, FALSE, 1050 );
	mouse.update();
	TEST_ASSERT( mouse.getMouseStatus()->leftState == MBS_Up );

	mouse.pushMouseButton( SDLMouse::BUTTON_LEFT, TRUE, 1200 );
	mouse.update();
	TEST_ASSERT( mouse.getMouseStatus()->leftState == MBS_DoubleClick );

	mouse.pushMouseButton( SDLMouse::BUTTON_LEFT, FALSE, 1250 );
	mouse.update();
	TEST_ASSERT( mouse.getMouseStatus()->leftState == MBS_Up );

	// Click after double-click timeout must be single Down, not DoubleClick
	mouse.pushMouseButton( SDLMouse::BUTTON_LEFT, TRUE, 2000 );
	mouse.update();
	TEST_ASSERT( mouse.getMouseStatus()->leftState == MBS_Down );

	mouse.pushMouseButton( SDLMouse::BUTTON_LEFT, FALSE, 2050 );
	mouse.update();

	// Click far away within time threshold must be single Down, not DoubleClick
	mouse.pushMouseMove( 500, 400, 2100 );
	mouse.pushMouseButton( SDLMouse::BUTTON_LEFT, TRUE, 2150 );
	mouse.update();
	TEST_ASSERT( mouse.getMouseStatus()->pos.x == 500 );
	TEST_ASSERT( mouse.getMouseStatus()->pos.y == 400 );
	TEST_ASSERT( mouse.getMouseStatus()->leftState == MBS_Down );

	// Right & middle buttons
	mouse.pushMouseButton( SDLMouse::BUTTON_RIGHT, TRUE, 2200 );
	mouse.update();
	TEST_ASSERT( mouse.getMouseStatus()->rightState == MBS_Down );
	mouse.pushMouseButton( SDLMouse::BUTTON_RIGHT, FALSE, 2220 );
	mouse.update();
	TEST_ASSERT( mouse.getMouseStatus()->rightState == MBS_Up );

	// Wheel delta accumulation
	mouse.pushMouseWheel( MOUSE_WHEEL_DELTA, 2300 );
	mouse.pushMouseWheel( MOUSE_WHEEL_DELTA, 2305 );
	mouse.pushMouseWheel( -MOUSE_WHEEL_DELTA, 2310 );
	mouse.update();
	TEST_ASSERT( mouse.getWheelDelta() == MOUSE_WHEEL_DELTA );
	TEST_ASSERT( mouse.getMouseStatus()->wheelPos == MOUSE_WHEEL_DELTA );

	// Visibility, cursor, capture hooks
	mouse.setVisibility( TRUE );
	TEST_ASSERT( mouse.getVisibility() == TRUE );
	mouse.setVisibility( FALSE );
	TEST_ASSERT( mouse.getVisibility() == FALSE );
	mouse.setCursor( Mouse::NORMAL );
	TEST_ASSERT( mouse.getMouseCursor() == Mouse::NORMAL );
	mouse.capture();
	TEST_ASSERT( mouse.isCaptured() == TRUE );
	mouse.releaseCapture();
	TEST_ASSERT( mouse.isCaptured() == FALSE );
}

void testSingleInstanceLockAndRuntime()
{
	char lockName[ 128 ];
	std::snprintf( lockName, sizeof( lockName ), "cnc-zh-test-lock-%ld.lock",
	               static_cast<long>( getpid() ) );

	LinuxSingleInstanceLock lock1( lockName );
	LinuxSingleInstanceLock lock2( lockName );

	Bool alreadyRunning = TRUE;
	TEST_ASSERT( lock1.acquire( &alreadyRunning ) == TRUE );
	TEST_ASSERT( alreadyRunning == FALSE );
	TEST_ASSERT( lock1.isLocked() == TRUE );

	// Second concurrent lock attempt must fail with alreadyRunning == TRUE
	alreadyRunning = FALSE;
	TEST_ASSERT( lock2.acquire( &alreadyRunning ) == FALSE );
	TEST_ASSERT( alreadyRunning == TRUE );
	TEST_ASSERT( lock2.isLocked() == FALSE );

	// Release first lock; second lock must now succeed
	lock1.release();
	TEST_ASSERT( lock1.isLocked() == FALSE );

	alreadyRunning = TRUE;
	TEST_ASSERT( lock2.acquire( &alreadyRunning ) == TRUE );
	TEST_ASSERT( alreadyRunning == FALSE );
	TEST_ASSERT( lock2.isLocked() == TRUE );

	std::string lockPath = lock2.lockPath();
	lock2.release();
	unlink( lockPath.c_str() );

	// Test LinuxMainRuntime CLI preservation, -win detection, lock, and headless pump
	char arg0[] = "generalszh";
	char arg1[] = "-win";
	char arg2[] = "-quickstart";
	char arg3[] = "-xres";
	char arg4[] = "1920";
	char *argv[] = { arg0, arg1, arg2, arg3, arg4, NULL };

	LinuxMainRuntime runtime;
	LinuxMainRuntime::Config cfg;
	cfg.createWindow = FALSE;
	cfg.lockName = lockName;

	TEST_ASSERT( runtime.initialize( 5, argv, cfg ) == TRUE );
	TEST_ASSERT( runtime.isInitialized() == TRUE );
	TEST_ASSERT( runtime.isAlreadyRunning() == FALSE );
	TEST_ASSERT( ApplicationIsWindowed == TRUE );
	TEST_ASSERT( runtime.getArgc() == 5 );
	TEST_ASSERT( std::strcmp( runtime.getArgv()[ 0 ], "generalszh" ) == 0 );
	TEST_ASSERT( std::strcmp( runtime.getArgv()[ 1 ], "-win" ) == 0 );
	TEST_ASSERT( std::strcmp( runtime.getArgv()[ 2 ], "-quickstart" ) == 0 );
	TEST_ASSERT( std::strcmp( runtime.getArgv()[ 3 ], "-xres" ) == 0 );
	TEST_ASSERT( std::strcmp( runtime.getArgv()[ 4 ], "1920" ) == 0 );
	TEST_ASSERT( runtime.serviceLinuxOS() == TRUE );

	// Concurrent runtime on the same lock must report alreadyRunning
	LinuxMainRuntime runtime2;
	TEST_ASSERT( runtime2.initialize( 5, argv, cfg ) == FALSE );
	TEST_ASSERT( runtime2.isAlreadyRunning() == TRUE );

	std::string rtLockPath = runtime.getInstanceLock().lockPath();
	runtime.shutdown();
	unlink( rtLockPath.c_str() );
}

} // namespace

__attribute__( ( constructor( 101 ) ) ) static void preInitMemoryManagerForStaticCtors()
{
	if ( TheMemoryPoolFactory == NULL )
	{
		initMemoryManager();
	}
}

int main()
{
	if ( TheMemoryPoolFactory == NULL )
		initMemoryManager();
	testFFmpegVideoPlayer();
	testSDLKeyboard();
	testSDLMouse();
	testSingleInstanceLockAndRuntime();
	std::printf( "All video, input, and LinuxMain tests passed!\n" );
	return 0;
}
