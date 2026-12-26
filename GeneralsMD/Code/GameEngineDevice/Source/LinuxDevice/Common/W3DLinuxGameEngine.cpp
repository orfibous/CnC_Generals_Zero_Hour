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

// FILE: LinuxDevice/Common/W3DLinuxGameEngine.cpp ////////////////////////////
// Concrete Linux GameEngine wiring W3DDevice factories and CreateGameEngine().
///////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"

#include "LinuxDevice/Common/W3DLinuxGameEngine.h"
#include "W3DDevice/Common/W3DFunctionLexicon.h"
#include "W3DDevice/Common/W3DModuleFactory.h"
#include "W3DDevice/Common/W3DRadar.h"
#include "W3DDevice/Common/W3DThingFactory.h"
#include "W3DDevice/GameClient/W3DGameClient.h"
#include "W3DDevice/GameClient/W3DParticleSys.h"
#include "W3DDevice/GameClient/W3DWebBrowser.h"
#include "W3DDevice/GameLogic/W3DGameLogic.h"

W3DLinuxGameEngine::W3DLinuxGameEngine()
{
}

W3DLinuxGameEngine::~W3DLinuxGameEngine()
{
}

GameLogic *W3DLinuxGameEngine::createGameLogic( void )
{
	return NEW W3DGameLogic;
}

GameClient *W3DLinuxGameEngine::createGameClient( void )
{
	return NEW W3DGameClient;
}

ModuleFactory *W3DLinuxGameEngine::createModuleFactory( void )
{
	return NEW W3DModuleFactory;
}

ThingFactory *W3DLinuxGameEngine::createThingFactory( void )
{
	return NEW W3DThingFactory;
}

FunctionLexicon *W3DLinuxGameEngine::createFunctionLexicon( void )
{
	return NEW W3DFunctionLexicon;
}

Radar *W3DLinuxGameEngine::createRadar( void )
{
	return NEW W3DRadar;
}

WebBrowser *W3DLinuxGameEngine::createWebBrowser( void )
{
	return NEW W3DWebBrowser;
}

ParticleSystemManager *W3DLinuxGameEngine::createParticleSystemManager( void )
{
	return NEW W3DParticleSystemManager;
}

GameEngine *CreateGameEngine( void )
{
	return NEW W3DLinuxGameEngine;
}
