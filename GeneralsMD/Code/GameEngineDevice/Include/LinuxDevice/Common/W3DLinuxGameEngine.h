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

// FILE: LinuxDevice/Common/W3DLinuxGameEngine.h //////////////////////////////
// Concrete Linux GameEngine wiring W3DDevice renderer/logic/client factories
// onto LinuxGameEngine's POSIX/BIG filesystem, OpenAL Soft audio, FFmpeg video,
// and SDL2/SDL3 input subsystems.
///////////////////////////////////////////////////////////////////////////////

#pragma once

#ifndef __W3DLINUXGAMEENGINE_H_
#define __W3DLINUXGAMEENGINE_H_

#include "LinuxDevice/Common/LinuxGameEngine.h"

class W3DLinuxGameEngine : public LinuxGameEngine
{
public:
	W3DLinuxGameEngine();
	virtual ~W3DLinuxGameEngine();

protected:
	virtual GameLogic *createGameLogic( void ) override;
	virtual GameClient *createGameClient( void ) override;
	virtual ModuleFactory *createModuleFactory( void ) override;
	virtual ThingFactory *createThingFactory( void ) override;
	virtual FunctionLexicon *createFunctionLexicon( void ) override;
	virtual Radar *createRadar( void ) override;
	virtual WebBrowser *createWebBrowser( void ) override;
	virtual ParticleSystemManager *createParticleSystemManager( void ) override;
};

#endif // __W3DLINUXGAMEENGINE_H_
