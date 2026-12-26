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

// FILE: LinuxDevice/GameClient/SDLMouse.cpp //////////////////////////////////
// Linux SDL2/SDL3 + headless-injectable mouse device replacing Win32Mouse.
///////////////////////////////////////////////////////////////////////////////

#include "LinuxDevice/GameClient/SDLMouse.h"

#include <cstring>

#include <Platform/PlatformCompat.h>

#include "Common/GlobalData.h"
#include "Common/MessageStream.h"
#include "GameClient/Display.h"
#include "GameClient/DisplayStringManager.h"
#include "GameClient/GameClient.h"
#include "GameClient/GameFont.h"
#include "GameClient/GameText.h"
#include "GameClient/GlobalLanguage.h"

#if defined(CNC_HAVE_SDL3)
#include <SDL3/SDL.h>
#elif defined(CNC_HAVE_SDL2)
#include <SDL2/SDL.h>
#endif

SDLMouse *TheSDLMouse = NULL;

//=============================================================================
// SDLMouse
//=============================================================================

SDLMouse::SDLMouse( void )
: m_head( 0 ),
  m_tail( 0 ),
  m_count( 0 ),
  m_doubleClickTimeMs( DEFAULT_DOUBLE_CLICK_MS ),
  m_wheelDeltaThisFrame( 0 ),
  m_lostFocus( FALSE ),
  m_captured( FALSE )
{
	std::memset( m_eventQueue, 0, sizeof( m_eventQueue ) );
	m_lastPos.x = 0;
	m_lastPos.y = 0;

	for ( Int i = 0; i < NUM_MOUSE_BUTTONS; ++i )
	{
		m_lastClickTimeMs[ i ] = 0;
		m_lastClickPos[ i ].x = 0;
		m_lastClickPos[ i ].y = 0;
		m_lastClickValid[ i ] = FALSE;
	}
}

SDLMouse::~SDLMouse( void )
{
	if ( TheSDLMouse == this )
	{
		TheSDLMouse = NULL;
	}
}

void SDLMouse::init( void )
{
	if ( TheDisplayStringManager != NULL &&
	     TheFontLibrary != NULL &&
	     TheGlobalLanguageData != NULL )
	{
		Mouse::init();
	}
	else
	{
		// Safe headless initialization when UI singletons are not instantiated yet.
		if ( TheGlobalData && TheGlobalData->m_winCursors )
			m_currentRedrawMode = RM_WINDOWS;
		m_numAxes = 2;
		m_forceFeedback = FALSE;
		m_tooltipString.clear();
		m_displayTooltip = FALSE;
		std::memset( m_mouseEvents, 0, sizeof( m_mouseEvents ) );
		std::memset( &m_currMouse, 0, sizeof( m_currMouse ) );
		std::memset( &m_prevMouse, 0, sizeof( m_prevMouse ) );
		m_minX = 0;
		m_maxX = 799;
		m_minY = 0;
		m_maxY = 599;
		m_inputFrame = 0;
		m_deadInputFrame = 0;
		m_eventsThisFrame = 0;
		m_currentCursor = ARROW;
	}

	m_numButtons = NUM_MOUSE_BUTTONS;
	m_inputMovesAbsolute = TRUE;
	m_wheelDeltaThisFrame = 0;
	m_lostFocus = FALSE;
	m_captured = FALSE;
	m_lastPos.x = clampX( m_currMouse.pos.x );
	m_lastPos.y = clampY( m_currMouse.pos.y );

	clearEventQueue();
	for ( Int i = 0; i < NUM_MOUSE_BUTTONS; ++i )
	{
		m_lastClickTimeMs[ i ] = 0;
		m_lastClickPos[ i ].x = 0;
		m_lastClickPos[ i ].y = 0;
		m_lastClickValid[ i ] = FALSE;
	}
}

void SDLMouse::reset( void )
{
	Mouse::reset();
	clearEventQueue();
	m_wheelDeltaThisFrame = 0;
}

void SDLMouse::update( void )
{
	m_wheelDeltaThisFrame = 0;
	Mouse::update();

	for ( Int i = 0; i < m_eventsThisFrame; ++i )
	{
		m_wheelDeltaThisFrame += m_mouseEvents[ i ].wheelPos;
	}

	// In full engine mode, GameClient calls createStreamMessages() which invokes
	// processMouseEvent(i) per event. When running headless (no MessageStream),
	// advance m_currMouse here so getMouseStatus() reflects queued events immediately.
	if ( TheMessageStream == NULL && m_eventsThisFrame > 0 )
	{
		for ( Int i = 0; i < m_eventsThisFrame; ++i )
		{
			processMouseEvent( i );
		}
		m_currMouse.wheelPos = m_wheelDeltaThisFrame;
		m_prevMouse.wheelPos = m_wheelDeltaThisFrame;
	}
}

void SDLMouse::initCursorResources( void )
{
	// Cursor image loading is handled by the Phase 5 renderer / SDL cursor backend.
}

Int SDLMouse::clampX( Int x ) const
{
	if ( x < m_minX )
		return m_minX;
	if ( x > m_maxX )
		return m_maxX;
	return x;
}

Int SDLMouse::clampY( Int y ) const
{
	if ( y < m_minY )
		return m_minY;
	if ( y > m_maxY )
		return m_maxY;
	return y;
}

void SDLMouse::setPosition( Int x, Int y )
{
	const Int cx = clampX( x );
	const Int cy = clampY( y );
	Mouse::setPosition( cx, cy );
	m_lastPos.x = cx;
	m_lastPos.y = cy;
}

void SDLMouse::setCursor( MouseCursor cursor )
{
	if ( m_cursorTextDisplayString != NULL && TheGameText != NULL )
	{
		Mouse::setCursor( cursor );
	}
	m_currentCursor = cursor;
}

void SDLMouse::capture( void )
{
	m_captured = TRUE;
#if defined(CNC_HAVE_SDL3)
	if ( SDL_WasInit( SDL_INIT_VIDEO ) != 0 )
	{
		SDL_CaptureMouse( true );
	}
#elif defined(CNC_HAVE_SDL2)
	if ( SDL_WasInit( SDL_INIT_VIDEO ) != 0 )
	{
		SDL_CaptureMouse( SDL_TRUE );
	}
#endif
}

void SDLMouse::releaseCapture( void )
{
	m_captured = FALSE;
#if defined(CNC_HAVE_SDL3)
	if ( SDL_WasInit( SDL_INIT_VIDEO ) != 0 )
	{
		SDL_CaptureMouse( false );
	}
#elif defined(CNC_HAVE_SDL2)
	if ( SDL_WasInit( SDL_INIT_VIDEO ) != 0 )
	{
		SDL_CaptureMouse( SDL_FALSE );
	}
#endif
}

void SDLMouse::setVisibility( Bool visible )
{
	Mouse::setVisibility( visible );
#if defined(CNC_HAVE_SDL3)
	if ( SDL_WasInit( SDL_INIT_VIDEO ) != 0 )
	{
		if ( visible )
			SDL_ShowCursor();
		else
			SDL_HideCursor();
	}
#elif defined(CNC_HAVE_SDL2)
	if ( SDL_WasInit( SDL_INIT_VIDEO ) != 0 )
	{
		SDL_ShowCursor( visible ? SDL_ENABLE : SDL_DISABLE );
	}
#endif
}

void SDLMouse::setMouseLimits( void )
{
	Mouse::setMouseLimits();
	m_lastPos.x = clampX( m_lastPos.x );
	m_lastPos.y = clampY( m_lastPos.y );
}

void SDLMouse::setMouseLimits( Int minX, Int minY, Int maxX, Int maxY )
{
	m_minX = minX;
	m_minY = minY;
	m_maxX = ( maxX >= minX ) ? maxX : minX;
	m_maxY = ( maxY >= minY ) ? maxY : minY;
	m_lastPos.x = clampX( m_lastPos.x );
	m_lastPos.y = clampY( m_lastPos.y );
	m_currMouse.pos.x = clampX( m_currMouse.pos.x );
	m_currMouse.pos.y = clampY( m_currMouse.pos.y );
}

void SDLMouse::clearEventQueue( void )
{
	std::memset( m_eventQueue, 0, sizeof( m_eventQueue ) );
	m_head = 0;
	m_tail = 0;
	m_count = 0;
}

void SDLMouse::enqueueEvent( const QueuedMouseEvent &ev )
{
	if ( m_count >= Mouse::NUM_MOUSE_EVENTS )
		return;

	m_eventQueue[ m_tail ] = ev;
	m_tail = ( m_tail + 1 ) % Mouse::NUM_MOUSE_EVENTS;
	m_count++;
}

void SDLMouse::pushMouseMove( Int x, Int y, UnsignedInt timestampMs )
{
	if ( m_lostFocus )
		return;

	const Int cx = clampX( x );
	const Int cy = clampY( y );
	m_lastPos.x = cx;
	m_lastPos.y = cy;

	QueuedMouseEvent ev;
	std::memset( &ev, 0, sizeof( ev ) );
	ev.kind = EVENT_MOVE;
	ev.x = cx;
	ev.y = cy;
	ev.time = ( timestampMs != 0 ) ? timestampMs : PlatformGetTimeMs();
	enqueueEvent( ev );
}

void SDLMouse::pushMouseButton( MouseButton button, Bool pressed, UnsignedInt timestampMs )
{
	if ( m_lostFocus )
		return;
	if ( button < 0 || button >= NUM_MOUSE_BUTTONS )
		return;

	const UnsignedInt now = ( timestampMs != 0 ) ? timestampMs : PlatformGetTimeMs();
	MouseButtonState state = MBS_Up;

	if ( pressed )
	{
		const Int dx = m_lastPos.x - m_lastClickPos[ button ].x;
		const Int dy = m_lastPos.y - m_lastClickPos[ button ].y;
		const Int distSq = dx * dx + dy * dy;
		const UnsignedInt elapsed = now - m_lastClickTimeMs[ button ];

		if ( m_lastClickValid[ button ] &&
		     elapsed <= m_doubleClickTimeMs &&
		     distSq <= CLICK_DISTANCE_DELTA_SQUARED )
		{
			state = MBS_DoubleClick;
			m_lastClickValid[ button ] = FALSE;
		}
		else
		{
			state = MBS_Down;
			m_lastClickValid[ button ] = TRUE;
			m_lastClickTimeMs[ button ] = now;
			m_lastClickPos[ button ] = m_lastPos;
		}
	}

	QueuedMouseEvent ev;
	std::memset( &ev, 0, sizeof( ev ) );
	ev.kind = EVENT_BUTTON;
	ev.x = m_lastPos.x;
	ev.y = m_lastPos.y;
	ev.button = button;
	ev.buttonState = state;
	ev.time = now;
	enqueueEvent( ev );
}

void SDLMouse::pushMouseWheel( Int delta, UnsignedInt timestampMs )
{
	if ( m_lostFocus || delta == 0 )
		return;

	const UnsignedInt now = ( timestampMs != 0 ) ? timestampMs : PlatformGetTimeMs();

	// Coalesce consecutive wheel events at the same cursor position.
	if ( m_count > 0 )
	{
		const UnsignedInt lastIdx = ( m_tail + Mouse::NUM_MOUSE_EVENTS - 1 ) % Mouse::NUM_MOUSE_EVENTS;
		QueuedMouseEvent &prev = m_eventQueue[ lastIdx ];
		if ( prev.kind == EVENT_WHEEL && prev.x == m_lastPos.x && prev.y == m_lastPos.y )
		{
			prev.wheelDelta += delta;
			prev.time = now;
			return;
		}
	}

	QueuedMouseEvent ev;
	std::memset( &ev, 0, sizeof( ev ) );
	ev.kind = EVENT_WHEEL;
	ev.x = m_lastPos.x;
	ev.y = m_lastPos.y;
	ev.wheelDelta = delta;
	ev.time = now;
	enqueueEvent( ev );
}

UnsignedByte SDLMouse::getMouseEvent( MouseIO *result, Bool flush )
{
	(void)flush;

	if ( !result || m_count == 0 )
		return MOUSE_NONE;

	const QueuedMouseEvent ev = m_eventQueue[ m_head ];
	m_head = ( m_head + 1 ) % Mouse::NUM_MOUSE_EVENTS;
	m_count--;

	std::memset( result, 0, sizeof( MouseIO ) );
	result->leftState = MBS_Up;
	result->middleState = MBS_Up;
	result->rightState = MBS_Up;
	result->pos.x = ev.x;
	result->pos.y = ev.y;
	result->time = ev.time;

	UnsignedInt frame = 1;
	if ( TheGameClient != NULL )
	{
		const UnsignedInt clientFrame = TheGameClient->getFrame();
		frame = ( clientFrame != 0 ) ? clientFrame : 1;
	}
	else if ( m_inputFrame != 0 )
	{
		frame = m_inputFrame;
	}

	switch ( ev.kind )
	{
		case EVENT_MOVE:
			break;

		case EVENT_WHEEL:
			result->wheelPos = ev.wheelDelta;
			break;

		case EVENT_BUTTON:
			switch ( ev.button )
			{
				case BUTTON_LEFT:
					result->leftState = ev.buttonState;
					result->leftFrame = static_cast<Int>( frame );
					break;
				case BUTTON_MIDDLE:
					result->middleState = ev.buttonState;
					result->middleFrame = static_cast<Int>( frame );
					break;
				case BUTTON_RIGHT:
					result->rightState = ev.buttonState;
					result->rightFrame = static_cast<Int>( frame );
					break;
				default:
					break;
			}
			break;

		default:
			return MOUSE_NONE;
	}

	return MOUSE_OK;
}

#if defined(CNC_HAVE_SDL3)
void SDLMouse::handleSDLEvent( const SDL_Event &event )
{
	switch ( event.type )
	{
		case SDL_EVENT_MOUSE_MOTION:
			pushMouseMove( static_cast<Int>( event.motion.x ),
			               static_cast<Int>( event.motion.y ),
			               PlatformGetTimeMs() );
			break;

		case SDL_EVENT_MOUSE_BUTTON_DOWN:
		case SDL_EVENT_MOUSE_BUTTON_UP:
		{
			m_lastPos.x = clampX( static_cast<Int>( event.button.x ) );
			m_lastPos.y = clampY( static_cast<Int>( event.button.y ) );
			MouseButton btn = BUTTON_LEFT;
			if ( event.button.button == SDL_BUTTON_LEFT )
				btn = BUTTON_LEFT;
			else if ( event.button.button == SDL_BUTTON_MIDDLE )
				btn = BUTTON_MIDDLE;
			else if ( event.button.button == SDL_BUTTON_RIGHT )
				btn = BUTTON_RIGHT;
			else
				return;

			pushMouseButton( btn, event.type == SDL_EVENT_MOUSE_BUTTON_DOWN ? TRUE : FALSE,
			                 PlatformGetTimeMs() );
			break;
		}

		case SDL_EVENT_MOUSE_WHEEL:
		{
			const Int delta = static_cast<Int>( event.wheel.y * static_cast<float>( MOUSE_WHEEL_DELTA ) );
			if ( delta != 0 )
				pushMouseWheel( delta, PlatformGetTimeMs() );
			break;
		}

		default:
			break;
	}
}
#elif defined(CNC_HAVE_SDL2)
void SDLMouse::handleSDLEvent( const SDL_Event &event )
{
	switch ( event.type )
	{
		case SDL_MOUSEMOTION:
			pushMouseMove( static_cast<Int>( event.motion.x ),
			               static_cast<Int>( event.motion.y ),
			               PlatformGetTimeMs() );
			break;

		case SDL_MOUSEBUTTONDOWN:
		case SDL_MOUSEBUTTONUP:
		{
			m_lastPos.x = clampX( static_cast<Int>( event.button.x ) );
			m_lastPos.y = clampY( static_cast<Int>( event.button.y ) );
			MouseButton btn = BUTTON_LEFT;
			if ( event.button.button == SDL_BUTTON_LEFT )
				btn = BUTTON_LEFT;
			else if ( event.button.button == SDL_BUTTON_MIDDLE )
				btn = BUTTON_MIDDLE;
			else if ( event.button.button == SDL_BUTTON_RIGHT )
				btn = BUTTON_RIGHT;
			else
				return;

			pushMouseButton( btn, event.type == SDL_MOUSEBUTTONDOWN ? TRUE : FALSE,
			                 PlatformGetTimeMs() );
			break;
		}

		case SDL_MOUSEWHEEL:
		{
			const Int delta = static_cast<Int>( event.wheel.y ) * MOUSE_WHEEL_DELTA;
			if ( delta != 0 )
				pushMouseWheel( delta, PlatformGetTimeMs() );
			break;
		}

		default:
			break;
	}
}
#endif
