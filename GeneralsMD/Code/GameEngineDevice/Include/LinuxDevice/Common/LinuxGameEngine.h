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

// FILE: LinuxDevice/Common/LinuxGameEngine.h /////////////////////////////////
// Linux native GameEngine wiring POSIX/BIG filesystems, OpenAL Soft audio,
// FFmpeg video, SDL input, and POSIX OS event pumping.
///////////////////////////////////////////////////////////////////////////////

#pragma once

#ifndef __LINUXGAMEENGINE_H_
#define __LINUXGAMEENGINE_H_

#include "Common/GameEngine.h"

class VideoPlayerInterface;
class Keyboard;
class Mouse;

class LinuxGameEngine : public GameEngine
{
public:
	LinuxGameEngine();
	virtual ~LinuxGameEngine();

	virtual void init( void );
	virtual void reset( void );
	virtual void update( void );
	virtual void serviceWindowsOS( void );

	// Reusable Linux device factories (also callable by W3DGameClient in Phase 5)
	virtual VideoPlayerInterface *createVideoPlayer( void );
	virtual Keyboard *createKeyboard( void );
	virtual Mouse *createMouse( void );

protected:
	virtual LocalFileSystem *createLocalFileSystem( void );
	virtual ArchiveFileSystem *createArchiveFileSystem( void );
	virtual GameLogic *createGameLogic( void );
	virtual GameClient *createGameClient( void );
	virtual ModuleFactory *createModuleFactory( void );
	virtual ThingFactory *createThingFactory( void );
	virtual FunctionLexicon *createFunctionLexicon( void );
	virtual NetworkInterface *createNetwork( void );
	virtual Radar *createRadar( void );
	virtual WebBrowser *createWebBrowser( void );
	virtual AudioManager *createAudioManager( void );
	virtual ParticleSystemManager *createParticleSystemManager( void );
};

#endif // __LINUXGAMEENGINE_H_
