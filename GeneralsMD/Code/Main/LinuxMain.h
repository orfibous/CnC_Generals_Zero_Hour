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

// FILE: Main/LinuxMain.h /////////////////////////////////////////////////////
// POSIX/Linux entry point runtime, single-instance flock lock, and SDL pump.
///////////////////////////////////////////////////////////////////////////////

#pragma once

#ifndef __MAIN_LINUXMAIN_H_
#define __MAIN_LINUXMAIN_H_

#include <string>
#include <vector>

#include "Lib/BaseType.h"

#if defined(CNC_HAVE_SDL3) || defined(CNC_HAVE_SDL2)
struct SDL_Window;
#endif

//=============================================================================
// LinuxSingleInstanceLock
//=============================================================================
/** POSIX flock-based single-instance guard in $XDG_RUNTIME_DIR (fallback /tmp)
 *  replacing Win32 CreateMutex(GENERALS_GUID). */
class LinuxSingleInstanceLock
{
public:
	explicit LinuxSingleInstanceLock( const char *lockName = NULL );
	~LinuxSingleInstanceLock();

	LinuxSingleInstanceLock( const LinuxSingleInstanceLock & ) = delete;
	LinuxSingleInstanceLock &operator=( const LinuxSingleInstanceLock & ) = delete;

	/// Acquire exclusive non-blocking flock. Sets *alreadyRunning = TRUE when
	/// another instance currently holds the lock.
	void				setLockName( const char *lockName );
	Bool				acquire( Bool *alreadyRunning = NULL );
	void				release( void );

	Bool				isLocked( void ) const { return m_fd >= 0; }
	const std::string&	lockPath( void ) const { return m_lockPath; }

	/// Resolve runtime lock directory ($XDG_RUNTIME_DIR if writable, else /tmp).
	static std::string	resolveLockDirectory( void );

private:
	std::string	m_lockPath;
	int			m_fd;
};

//=============================================================================
// LinuxMainRuntime
//=============================================================================
/** Reusable Linux application lifecycle runtime: CLI preservation, single-instance
 *  guard, optional SDL2/SDL3 window creation, and OS/SDL event pump. */
class LinuxMainRuntime
{
public:
	struct Config
	{
		Int			width;
		Int			height;
		Bool		windowed;
		Bool		createWindow;
		const char	*windowTitle;
		const char	*lockName;

		Config()
		: width( 800 ),
		  height( 600 ),
		  windowed( FALSE ),
		  createWindow( TRUE ),
		  windowTitle( "Command & Conquer: Generals - Zero Hour" ),
		  lockName( NULL )
		{
		}
	};

	LinuxMainRuntime();
	~LinuxMainRuntime();

	LinuxMainRuntime( const LinuxMainRuntime & ) = delete;
	LinuxMainRuntime &operator=( const LinuxMainRuntime & ) = delete;

	/// Initialize CLI args, acquire single-instance lock, and optionally create
	/// an SDL2/SDL3 window. Returns FALSE if another instance is running or init fails.
	Bool	initialize( int argc, char *argv[], const Config &config = Config() );
	void	shutdown( void );

	/// Pump SDL2/SDL3 window/input events (clean no-op when built headless without SDL).
	/// Returns FALSE if a quit event was received.
	Bool	serviceLinuxOS( void );

	/// Full entry helper for POSIX main().
	int		runGameMain( int argc, char *argv[] );

	Bool	isInitialized( void ) const { return m_initialized; }
	Bool	isAlreadyRunning( void ) const { return m_alreadyRunning; }
	Bool	isActive( void ) const { return m_isActive; }
	Bool	isQuitRequested( void ) const { return m_quitRequested; }

	int		getArgc( void ) const { return static_cast<int>( m_argStorage.size() ); }
	char**	getArgv( void ) { return m_argvPtrs.empty() ? NULL : m_argvPtrs.data(); }

	const LinuxSingleInstanceLock& getInstanceLock( void ) const { return m_instanceLock; }

#if defined(CNC_HAVE_SDL3) || defined(CNC_HAVE_SDL2)
	SDL_Window*	getSDLWindow( void ) const { return m_sdlWindow; }
#else
	void*		getSDLWindow( void ) const { return NULL; }
#endif

private:
	LinuxSingleInstanceLock		m_instanceLock;
	std::vector<std::string>	m_argStorage;
	std::vector<char*>			m_argvPtrs;
	Bool						m_initialized;
	Bool						m_alreadyRunning;
	Bool						m_isActive;
	Bool						m_quitRequested;
	Bool						m_sdlInitialized;

#if defined(CNC_HAVE_SDL3) || defined(CNC_HAVE_SDL2)
	SDL_Window					*m_sdlWindow;
#endif
};

// Externals matching WinMain.h / GameEngine conventions
extern Bool				ApplicationIsWindowed;
extern LinuxMainRuntime	*TheLinuxMainRuntime;

/// Convenience hook called from GameEngine::serviceWindowsOS() on Linux.
void ServiceLinuxOS( void );

#endif // __MAIN_LINUXMAIN_H_
