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

// FILE: LinuxDevice/Common/LinuxGameEngine.cpp ///////////////////////////////
// Linux native GameEngine implementation.
///////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"

#include "LinuxDevice/Common/LinuxGameEngine.h"
#include "LinuxDevice/Common/LinuxBIGFileSystem.h"
#include "LinuxDevice/Common/LinuxLocalFileSystem.h"
#include "LinuxDevice/GameClient/SDLKeyboard.h"
#include "LinuxDevice/GameClient/SDLMouse.h"
#include "OpenALAudioDevice/OpenALAudioManager.h"
#include "VideoDevice/FFmpeg/FFmpegVideoPlayer.h"
#include "Common/FunctionLexicon.h"
#include "Common/ModuleFactory.h"
#include "Common/ThingFactory.h"
#include "GameNetwork/NetworkInterface.h"
#include "GameNetwork/WOLBrowser/WebBrowser.h"
#include "Main/LinuxMain.h"

LinuxGameEngine::LinuxGameEngine()
{
}

LinuxGameEngine::~LinuxGameEngine()
{
}

void LinuxGameEngine::init( void )
{
	GameEngine::init();
}

void LinuxGameEngine::reset( void )
{
	GameEngine::reset();
}

void LinuxGameEngine::update( void )
{
	GameEngine::update();
	serviceWindowsOS();
}

void LinuxGameEngine::serviceWindowsOS( void )
{
	ServiceLinuxOS();
	if ( TheLinuxMainRuntime != NULL && TheLinuxMainRuntime->isQuitRequested() )
	{
		setQuitting( TRUE );
	}
}

VideoPlayerInterface *LinuxGameEngine::createVideoPlayer( void )
{
	return CreateFFmpegVideoPlayer();
}

Keyboard *LinuxGameEngine::createKeyboard( void )
{
	return NEW SDLKeyboard;
}

Mouse *LinuxGameEngine::createMouse( void )
{
	return NEW SDLMouse;
}

LocalFileSystem *LinuxGameEngine::createLocalFileSystem( void )
{
	return CreateLinuxLocalFileSystem();
}

ArchiveFileSystem *LinuxGameEngine::createArchiveFileSystem( void )
{
	return CreateLinuxBIGFileSystem();
}

GameLogic *LinuxGameEngine::createGameLogic( void )
{
	// Overridden by W3DGameLogic in Phase 5.
	return NULL;
}

GameClient *LinuxGameEngine::createGameClient( void )
{
	// Overridden by W3D renderer backend in Phase 5.
	return NULL;
}

ModuleFactory *LinuxGameEngine::createModuleFactory( void )
{
	return NEW ModuleFactory;
}

ThingFactory *LinuxGameEngine::createThingFactory( void )
{
	return NEW ThingFactory;
}

FunctionLexicon *LinuxGameEngine::createFunctionLexicon( void )
{
	return NEW FunctionLexicon;
}

NetworkInterface *LinuxGameEngine::createNetwork( void )
{
	return NetworkInterface::createNetwork();
}

Radar *LinuxGameEngine::createRadar( void )
{
	// Overridden by W3D renderer backend in Phase 5.
	return NULL;
}

WebBrowser *LinuxGameEngine::createWebBrowser( void )
{
	return NEW WebBrowser;
}

AudioManager *LinuxGameEngine::createAudioManager( void )
{
	return CreateOpenALAudioManager();
}

ParticleSystemManager *LinuxGameEngine::createParticleSystemManager( void )
{
	// Overridden by W3D renderer backend in Phase 5.
	return NULL;
}
