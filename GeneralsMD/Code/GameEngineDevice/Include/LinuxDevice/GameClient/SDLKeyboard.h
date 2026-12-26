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

// FILE: LinuxDevice/GameClient/SDLKeyboard.h /////////////////////////////////
// Linux SDL2/SDL3 + headless-injectable keyboard device replacing DirectInput.
///////////////////////////////////////////////////////////////////////////////

#pragma once

#ifndef __LINUXDEVICE_GAMECLIENT_SDLKEYBOARD_H_
#define __LINUXDEVICE_GAMECLIENT_SDLKEYBOARD_H_

#include "GameClient/Keyboard.h"

#if defined(CNC_HAVE_SDL3)
union SDL_Event;
#elif defined(CNC_HAVE_SDL2)
union SDL_Event;
#endif

//=============================================================================
// SDLKeyboard
//=============================================================================
class SDLKeyboard : public Keyboard
{
public:
	enum { EVENT_BUFFER_SIZE = 256 };

	SDLKeyboard( void );
	virtual ~SDLKeyboard( void );

	virtual void	init( void ) override;
	virtual void	reset( void ) override;
	virtual void	update( void ) override;
	virtual Bool	getCapsState( void ) override;

	/// Poll a single queued key event (KEY_NONE when queue is empty).
	virtual void	getKey( KeyboardIO *key ) override;

	/// Platform-neutral event injection queue (also used by SDL event handler & tests).
	void			pushKeyEvent( UnsignedByte key, Bool pressed );
	void			pushFocusLost( void );
	void			clearEventQueue( void );
	void			setCapsState( Bool capsOn ) { m_capsLockState = capsOn; }

	/// Translate a USB HID / SDL scancode to an engine KeyDefType (KEY_*) code.
	static UnsignedByte translateSDLScancode( Int sdlScancode );

#if defined(CNC_HAVE_SDL3) || defined(CNC_HAVE_SDL2)
	/// Process a raw SDL2/SDL3 keyboard event into the internal queue.
	void			handleSDLEvent( const SDL_Event &event );
#endif

protected:
	struct QueuedKeyEvent
	{
		UnsignedByte	key;
		Bool			pressed;
		UnsignedInt		sequence;
	};

	QueuedKeyEvent	m_eventQueue[ EVENT_BUFFER_SIZE ];
	UnsignedInt		m_head;
	UnsignedInt		m_tail;
	UnsignedInt		m_count;
	UnsignedInt		m_nextSequence;
	UnsignedInt		m_polledThisUpdate;
	Bool			m_capsLockState;
};

extern SDLKeyboard *TheSDLKeyboard;

#endif // __LINUXDEVICE_GAMECLIENT_SDLKEYBOARD_H_
