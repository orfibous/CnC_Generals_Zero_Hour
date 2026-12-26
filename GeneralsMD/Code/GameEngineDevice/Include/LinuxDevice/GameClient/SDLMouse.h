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

// FILE: LinuxDevice/GameClient/SDLMouse.h ////////////////////////////////////
// Linux SDL2/SDL3 + headless-injectable mouse device replacing Win32Mouse.
///////////////////////////////////////////////////////////////////////////////

#pragma once

#ifndef __LINUXDEVICE_GAMECLIENT_SDLMOUSE_H_
#define __LINUXDEVICE_GAMECLIENT_SDLMOUSE_H_

#include "GameClient/Mouse.h"

#if defined(CNC_HAVE_SDL3) || defined(CNC_HAVE_SDL2)
union SDL_Event;
#endif

//=============================================================================
// SDLMouse
//=============================================================================
class SDLMouse : public Mouse
{
public:
	enum MouseButton
	{
		BUTTON_LEFT = 0,
		BUTTON_MIDDLE = 1,
		BUTTON_RIGHT = 2,
		NUM_MOUSE_BUTTONS = 3
	};

	enum { DEFAULT_DOUBLE_CLICK_MS = 500 };

	SDLMouse( void );
	virtual ~SDLMouse( void );

	virtual void	init( void ) override;
	virtual void	reset( void ) override;
	virtual void	update( void ) override;
	virtual void	initCursorResources( void ) override;

	virtual void	setPosition( Int x, Int y ) override;
	virtual void	setCursor( MouseCursor cursor ) override;
	virtual void	capture( void ) override;
	virtual void	releaseCapture( void ) override;
	virtual void	setVisibility( Bool visible ) override;
	virtual void	setMouseLimits( void ) override;

	/// Explicit bounds override for windowed/headless usage.
	void			setMouseLimits( Int minX, Int minY, Int maxX, Int maxY );

	/// Platform-neutral event injection queue (also used by SDL event handler & tests).
	void			pushMouseMove( Int x, Int y, UnsignedInt timestampMs = 0 );
	void			pushMouseButton( MouseButton button, Bool pressed, UnsignedInt timestampMs = 0 );
	void			pushMouseWheel( Int delta, UnsignedInt timestampMs = 0 );
	void			clearEventQueue( void );

	void			lostFocus( Bool state ) { m_lostFocus = state; }
	Bool			hasLostFocus( void ) const { return m_lostFocus; }
	Bool			isCaptured( void ) const { return m_captured; }

	void			setDoubleClickTimeMs( UnsignedInt ms ) { m_doubleClickTimeMs = ms; }
	UnsignedInt		getDoubleClickTimeMs( void ) const { return m_doubleClickTimeMs; }
	Int				getWheelDelta( void ) const { return m_wheelDeltaThisFrame; }

#if defined(CNC_HAVE_SDL3) || defined(CNC_HAVE_SDL2)
	/// Process a raw SDL2/SDL3 mouse motion/button/wheel event into the queue.
	void			handleSDLEvent( const SDL_Event &event );
#endif

protected:
	enum EventKind
	{
		EVENT_NONE = 0,
		EVENT_MOVE,
		EVENT_BUTTON,
		EVENT_WHEEL
	};

	struct QueuedMouseEvent
	{
		EventKind			kind;
		Int					x;
		Int					y;
		Int					wheelDelta;
		MouseButton			button;
		MouseButtonState	buttonState;
		UnsignedInt			time;
	};

	virtual UnsignedByte	getMouseEvent( MouseIO *result, Bool flush ) override;
	void					enqueueEvent( const QueuedMouseEvent &ev );
	Int						clampX( Int x ) const;
	Int						clampY( Int y ) const;

	QueuedMouseEvent	m_eventQueue[ Mouse::NUM_MOUSE_EVENTS ];
	UnsignedInt			m_head;
	UnsignedInt			m_tail;
	UnsignedInt			m_count;

	ICoord2D			m_lastPos;
	UnsignedInt			m_doubleClickTimeMs;
	UnsignedInt			m_lastClickTimeMs[ NUM_MOUSE_BUTTONS ];
	ICoord2D			m_lastClickPos[ NUM_MOUSE_BUTTONS ];
	Bool				m_lastClickValid[ NUM_MOUSE_BUTTONS ];

	Int					m_wheelDeltaThisFrame;
	Bool				m_lostFocus;
	Bool				m_captured;
};

extern SDLMouse *TheSDLMouse;

#endif // __LINUXDEVICE_GAMECLIENT_SDLMOUSE_H_
