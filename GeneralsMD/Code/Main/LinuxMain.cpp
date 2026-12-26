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

// FILE: Main/LinuxMain.cpp ///////////////////////////////////////////////////
// POSIX/Linux entry point runtime, single-instance flock lock, and SDL pump.
///////////////////////////////////////////////////////////////////////////////

#include "LinuxMain.h"

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

#include <Platform/PlatformCompat.h>

#include "Common/AsciiString.h"
#include "Common/CriticalSection.h"
#include "Common/Debug.h"
#include "Common/GameAudio.h"
#include "Common/GameEngine.h"
#include "Common/GameMemory.h"
#include "Common/MessageStream.h"
#include "Common/version.h"
#include "GameClient/Keyboard.h"
#include "GameClient/Mouse.h"
#include "LinuxDevice/GameClient/SDLKeyboard.h"
#include "LinuxDevice/GameClient/SDLMouse.h"

#if defined(CNC_HAVE_SDL3)
#include <SDL3/SDL.h>
#elif defined(CNC_HAVE_SDL2)
#include <SDL2/SDL.h>
#endif

#ifndef CNC_LINUX_MAIN_ENTRY_ONLY
namespace {

// Mirrors GENERALS_GUID from WinMain.cpp
constexpr const char *kDefaultLockFileName =
	"cnc-generals-zh-685EAFF2-3216-4265-B047-251C5F4B82F3.lock";

} // namespace

// Globals
Bool ApplicationIsWindowed = FALSE;
LinuxMainRuntime *TheLinuxMainRuntime = NULL;

//=============================================================================
// LinuxSingleInstanceLock
//=============================================================================

std::string LinuxSingleInstanceLock::resolveLockDirectory( void )
{
	const char *xdgRuntimeDir = std::getenv( "XDG_RUNTIME_DIR" );
	if ( xdgRuntimeDir != NULL && xdgRuntimeDir[ 0 ] != '\0' )
	{
		struct stat st;
		if ( stat( xdgRuntimeDir, &st ) == 0 &&
		     S_ISDIR( st.st_mode ) &&
		     access( xdgRuntimeDir, W_OK | X_OK ) == 0 )
		{
			return std::string( xdgRuntimeDir );
		}
	}
	return std::string( "/tmp" );
}

LinuxSingleInstanceLock::LinuxSingleInstanceLock( const char *lockName )
: m_fd( -1 )
{
	setLockName( lockName );
}

void LinuxSingleInstanceLock::setLockName( const char *lockName )
{
	release();

	const char *effectiveName = ( lockName != NULL && lockName[ 0 ] != '\0' )
	                            ? lockName
	                            : kDefaultLockFileName;

	if ( effectiveName[ 0 ] == '/' )
	{
		m_lockPath = effectiveName;
	}
	else
	{
		std::string dir = resolveLockDirectory();
		if ( !dir.empty() && dir.back() != '/' )
			dir.push_back( '/' );
		m_lockPath = dir + effectiveName;
	}
}

LinuxSingleInstanceLock::~LinuxSingleInstanceLock()
{
	release();
}

Bool LinuxSingleInstanceLock::acquire( Bool *alreadyRunning )
{
	if ( alreadyRunning != NULL )
		*alreadyRunning = FALSE;

	if ( m_fd >= 0 )
		return TRUE;

	const int fd = open( m_lockPath.c_str(), O_CREAT | O_RDWR | O_CLOEXEC, 0600 );
	if ( fd < 0 )
	{
		return FALSE;
	}

	if ( flock( fd, LOCK_EX | LOCK_NB ) != 0 )
	{
		const int err = errno;
		close( fd );
		if ( alreadyRunning != NULL && ( err == EWOULDBLOCK || err == EAGAIN ) )
		{
			*alreadyRunning = TRUE;
		}
		return FALSE;
	}

	if ( ftruncate( fd, 0 ) == 0 )
	{
		char pidBuf[ 64 ];
		const int len = std::snprintf( pidBuf, sizeof( pidBuf ), "%ld\n",
		                               static_cast<long>( getpid() ) );
		if ( len > 0 )
		{
			const ssize_t ignored = write( fd, pidBuf, static_cast<size_t>( len ) );
			(void)ignored;
		}
	}

	m_fd = fd;
	return TRUE;
}

void LinuxSingleInstanceLock::release( void )
{
	if ( m_fd >= 0 )
	{
		flock( m_fd, LOCK_UN );
		close( m_fd );
		m_fd = -1;
	}
}

//=============================================================================
// LinuxMainRuntime
//=============================================================================

LinuxMainRuntime::LinuxMainRuntime()
: m_instanceLock( NULL ),
  m_initialized( FALSE ),
  m_alreadyRunning( FALSE ),
  m_isActive( TRUE ),
  m_quitRequested( FALSE ),
  m_sdlInitialized( FALSE )
#if defined(CNC_HAVE_SDL3) || defined(CNC_HAVE_SDL2)
  , m_sdlWindow( NULL )
#endif
{
}

LinuxMainRuntime::~LinuxMainRuntime()
{
	shutdown();
}

Bool LinuxMainRuntime::initialize( int argc, char *argv[], const Config &config )
{
	shutdown();

	m_alreadyRunning = FALSE;
	m_quitRequested = FALSE;
	m_isActive = TRUE;

	// Preserve all command-line arguments verbatim for GameMain(argc, argv).
	m_argStorage.clear();
	m_argvPtrs.clear();
	ApplicationIsWindowed = config.windowed;

	if ( argc > 0 && argv != NULL )
	{
		m_argStorage.reserve( static_cast<size_t>( argc ) );
		for ( int i = 0; i < argc; ++i )
		{
			m_argStorage.emplace_back( argv[ i ] != NULL ? argv[ i ] : "" );
			if ( i > 0 && stricmp( m_argStorage.back().c_str(), "-win" ) == 0 )
			{
				ApplicationIsWindowed = TRUE;
			}
		}

		m_argvPtrs.reserve( m_argStorage.size() + 1 );
		for ( std::string &arg : m_argStorage )
		{
			m_argvPtrs.push_back( &arg[ 0 ] );
		}
		m_argvPtrs.push_back( NULL );
	}

	// Configure lock name (custom or default).
	m_instanceLock.setLockName( config.lockName );

	Bool alreadyRunning = FALSE;
	if ( !m_instanceLock.acquire( &alreadyRunning ) )
	{
		m_alreadyRunning = alreadyRunning;
		return FALSE;
	}

#if defined(CNC_HAVE_SDL3)
	if ( config.createWindow )
	{
		if ( SDL_Init( SDL_INIT_VIDEO | SDL_INIT_EVENTS ) )
		{
			m_sdlInitialized = TRUE;
			SDL_WindowFlags flags = SDL_WINDOW_OPENGL;
			if ( !ApplicationIsWindowed )
				flags |= SDL_WINDOW_FULLSCREEN;

			m_sdlWindow = SDL_CreateWindow(
				config.windowTitle ? config.windowTitle : "Command & Conquer: Generals - Zero Hour",
				config.width > 0 ? config.width : 800,
				config.height > 0 ? config.height : 600,
				flags );
		}
	}
#elif defined(CNC_HAVE_SDL2)
	if ( config.createWindow )
	{
		if ( SDL_Init( SDL_INIT_VIDEO | SDL_INIT_EVENTS ) == 0 )
		{
			m_sdlInitialized = TRUE;
			Uint32 flags = SDL_WINDOW_SHOWN | SDL_WINDOW_OPENGL;
			if ( !ApplicationIsWindowed )
				flags |= SDL_WINDOW_FULLSCREEN_DESKTOP;

			m_sdlWindow = SDL_CreateWindow(
				config.windowTitle ? config.windowTitle : "Command & Conquer: Generals - Zero Hour",
				SDL_WINDOWPOS_CENTERED,
				SDL_WINDOWPOS_CENTERED,
				config.width > 0 ? config.width : 800,
				config.height > 0 ? config.height : 600,
				flags );
		}
	}
#else
	(void)config;
#endif

	m_initialized = TRUE;
	TheLinuxMainRuntime = this;
	return TRUE;
}

void LinuxMainRuntime::shutdown( void )
{
	if ( TheLinuxMainRuntime == this )
	{
		TheLinuxMainRuntime = NULL;
	}

#if defined(CNC_HAVE_SDL3) || defined(CNC_HAVE_SDL2)
	if ( m_sdlWindow != NULL )
	{
		SDL_DestroyWindow( m_sdlWindow );
		m_sdlWindow = NULL;
	}
	if ( m_sdlInitialized )
	{
		SDL_Quit();
		m_sdlInitialized = FALSE;
	}
#else
	m_sdlInitialized = FALSE;
#endif

	m_instanceLock.release();
	m_initialized = FALSE;
}

Bool LinuxMainRuntime::serviceLinuxOS( void )
{
#if defined(CNC_HAVE_SDL3)
	if ( !m_sdlInitialized )
		return m_quitRequested ? FALSE : TRUE;

	SDL_Event ev;
	while ( SDL_PollEvent( &ev ) )
	{
		switch ( ev.type )
		{
			case SDL_EVENT_QUIT:
			case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
				m_quitRequested = TRUE;
				if ( TheGameEngine != NULL && !TheGameEngine->getQuitting() && TheMessageStream != NULL )
				{
					TheMessageStream->appendMessage( GameMessage::MSG_META_DEMO_INSTANT_QUIT );
				}
				break;

			case SDL_EVENT_WINDOW_FOCUS_GAINED:
				m_isActive = TRUE;
				if ( TheKeyboard != NULL )
					TheKeyboard->resetKeys();
				if ( TheSDLMouse != NULL )
					TheSDLMouse->lostFocus( FALSE );
				if ( TheGameEngine != NULL )
					TheGameEngine->setIsActive( TRUE );
				if ( TheMouse != NULL )
					TheMouse->setMouseLimits();
				if ( TheAudio != NULL )
					TheAudio->regainFocus();
				break;

			case SDL_EVENT_WINDOW_FOCUS_LOST:
				m_isActive = FALSE;
				if ( TheKeyboard != NULL )
					TheKeyboard->resetKeys();
				if ( TheSDLMouse != NULL )
					TheSDLMouse->lostFocus( TRUE );
				if ( TheGameEngine != NULL )
					TheGameEngine->setIsActive( FALSE );
				if ( TheAudio != NULL )
					TheAudio->loseFocus();
				break;

			case SDL_EVENT_KEY_DOWN:
			case SDL_EVENT_KEY_UP:
				if ( TheSDLKeyboard != NULL )
					TheSDLKeyboard->handleSDLEvent( ev );
				break;

			case SDL_EVENT_MOUSE_MOTION:
			case SDL_EVENT_MOUSE_BUTTON_DOWN:
			case SDL_EVENT_MOUSE_BUTTON_UP:
			case SDL_EVENT_MOUSE_WHEEL:
				if ( TheSDLMouse != NULL )
					TheSDLMouse->handleSDLEvent( ev );
				break;

			default:
				break;
		}
	}
#elif defined(CNC_HAVE_SDL2)
	if ( !m_sdlInitialized )
		return m_quitRequested ? FALSE : TRUE;

	SDL_Event ev;
	while ( SDL_PollEvent( &ev ) )
	{
		switch ( ev.type )
		{
			case SDL_QUIT:
				m_quitRequested = TRUE;
				if ( TheGameEngine != NULL && !TheGameEngine->getQuitting() && TheMessageStream != NULL )
				{
					TheMessageStream->appendMessage( GameMessage::MSG_META_DEMO_INSTANT_QUIT );
				}
				break;

			case SDL_WINDOWEVENT:
				if ( ev.window.event == SDL_WINDOWEVENT_CLOSE )
				{
					m_quitRequested = TRUE;
					if ( TheGameEngine != NULL && !TheGameEngine->getQuitting() && TheMessageStream != NULL )
					{
						TheMessageStream->appendMessage( GameMessage::MSG_META_DEMO_INSTANT_QUIT );
					}
				}
				else if ( ev.window.event == SDL_WINDOWEVENT_FOCUS_GAINED )
				{
					m_isActive = TRUE;
					if ( TheKeyboard != NULL )
						TheKeyboard->resetKeys();
					if ( TheSDLMouse != NULL )
						TheSDLMouse->lostFocus( FALSE );
					if ( TheGameEngine != NULL )
						TheGameEngine->setIsActive( TRUE );
					if ( TheMouse != NULL )
						TheMouse->setMouseLimits();
					if ( TheAudio != NULL )
						TheAudio->regainFocus();
				}
				else if ( ev.window.event == SDL_WINDOWEVENT_FOCUS_LOST )
				{
					m_isActive = FALSE;
					if ( TheKeyboard != NULL )
						TheKeyboard->resetKeys();
					if ( TheSDLMouse != NULL )
						TheSDLMouse->lostFocus( TRUE );
					if ( TheGameEngine != NULL )
						TheGameEngine->setIsActive( FALSE );
					if ( TheAudio != NULL )
						TheAudio->loseFocus();
				}
				break;

			case SDL_KEYDOWN:
			case SDL_KEYUP:
				if ( TheSDLKeyboard != NULL )
					TheSDLKeyboard->handleSDLEvent( ev );
				break;

			case SDL_MOUSEMOTION:
			case SDL_MOUSEBUTTONDOWN:
			case SDL_MOUSEBUTTONUP:
			case SDL_MOUSEWHEEL:
				if ( TheSDLMouse != NULL )
					TheSDLMouse->handleSDLEvent( ev );
				break;

			default:
				break;
		}
	}
#endif

	return m_quitRequested ? FALSE : TRUE;
}

void ServiceLinuxOS( void )
{
	if ( TheLinuxMainRuntime != NULL )
	{
		TheLinuxMainRuntime->serviceLinuxOS();
	}
}
#endif // !CNC_LINUX_MAIN_ENTRY_ONLY

#ifndef CNC_LINUX_MAIN_NO_ENTRY

// Application globals referenced by GameEngine (normally in WinMain.cpp)
const Char *g_strFile = "Data/Generals.str";
const Char *g_csfFile = "Data/%s/Generals.csf";
static char s_appPrefix[] = "";
char *gAppPrefix = s_appPrefix;
HWND ApplicationHWnd = NULL;
HINSTANCE ApplicationHInstance = NULL;

static CriticalSection s_critSecUnicode;
static CriticalSection s_critSecDma;
static CriticalSection s_critSecMemoryPool;
static CriticalSection s_critSecDebugLog;

__attribute__( ( constructor( 101 ) ) ) static void preInitLinuxMemoryManager()
{
	TheUnicodeStringCriticalSection = &s_critSecUnicode;
	TheDmaCriticalSection = &s_critSecDma;
	TheMemoryPoolCriticalSection = &s_critSecMemoryPool;
	TheDebugLogCriticalSection = &s_critSecDebugLog;
	if ( TheMemoryPoolFactory == NULL )
	{
		initMemoryManager();
	}
}

int LinuxMainRuntime::runGameMain( int argc, char *argv[] )
{
	TheUnicodeStringCriticalSection = &s_critSecUnicode;
	TheDmaCriticalSection = &s_critSecDma;
	TheMemoryPoolCriticalSection = &s_critSecMemoryPool;
	TheDebugLogCriticalSection = &s_critSecDebugLog;

	DEBUG_INIT( DEBUG_FLAGS_DEFAULT );
	if ( TheMemoryPoolFactory == NULL )
	{
		initMemoryManager();
	}

	TheVersion = NEW Version;
	TheVersion->setVersion(
		1, 4, 0, 0,
		AsciiString( "linux" ),
		AsciiString( "linux-native" ),
		AsciiString( __TIME__ ),
		AsciiString( __DATE__ ) );

	Config cfg;
	if ( !initialize( argc, argv, cfg ) )
	{
		if ( m_alreadyRunning )
		{
			DEBUG_LOG( ( "Generals Zero Hour is already running... exiting.\n" ) );
		}
		delete TheVersion;
		TheVersion = NULL;
		shutdownMemoryManager();
		DEBUG_SHUTDOWN();
		TheUnicodeStringCriticalSection = NULL;
		TheDmaCriticalSection = NULL;
		TheMemoryPoolCriticalSection = NULL;
		TheDebugLogCriticalSection = NULL;
		return 0;
	}

	GameMain( getArgc(), getArgv() );

	shutdown();

	delete TheVersion;
	TheVersion = NULL;

	shutdownMemoryManager();
	DEBUG_SHUTDOWN();

	TheUnicodeStringCriticalSection = NULL;
	TheDmaCriticalSection = NULL;
	TheMemoryPoolCriticalSection = NULL;
	TheDebugLogCriticalSection = NULL;

	return 0;
}

int main( int argc, char *argv[] )
{
	for ( int i = 1; i < argc; ++i )
	{
		if ( argv[ i ] != NULL &&
		     ( std::strcmp( argv[ i ], "--version" ) == 0 ||
		       std::strcmp( argv[ i ], "-version" ) == 0 ) )
		{
			std::printf( "Command & Conquer: Generals - Zero Hour v1.04 (Linux Native x86_64, OpenGL 3.3 Core)\n" );
			return 0;
		}
	}

	LinuxMainRuntime runtime;
	return runtime.runGameMain( argc, argv );
}

#endif // CNC_LINUX_MAIN_NO_ENTRY
