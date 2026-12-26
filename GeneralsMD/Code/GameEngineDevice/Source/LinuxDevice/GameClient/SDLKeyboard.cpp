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

// FILE: LinuxDevice/GameClient/SDLKeyboard.cpp ///////////////////////////////
// Linux SDL2/SDL3 + headless-injectable keyboard device replacing DirectInput.
///////////////////////////////////////////////////////////////////////////////

#include "LinuxDevice/GameClient/SDLKeyboard.h"

#include <cstring>

#if defined(CNC_HAVE_SDL3)
#include <SDL3/SDL.h>
#elif defined(CNC_HAVE_SDL2)
#include <SDL2/SDL.h>
#endif

SDLKeyboard *TheSDLKeyboard = NULL;

namespace {

// Complete USB HID Usage Page 0x07 (identical to SDL2 & SDL3 SDL_Scancode) -> KeyDefs.h (KEY_*) table.
static const UnsignedByte kUsbHidToKeyDef[ 256 ] = {
	/* 0   */ KEY_NONE,
	/* 1   */ KEY_NONE,
	/* 2   */ KEY_NONE,
	/* 3   */ KEY_NONE,
	/* 4   */ KEY_A,          // SDL_SCANCODE_A
	/* 5   */ KEY_B,          // SDL_SCANCODE_B
	/* 6   */ KEY_C,          // SDL_SCANCODE_C
	/* 7   */ KEY_D,          // SDL_SCANCODE_D
	/* 8   */ KEY_E,          // SDL_SCANCODE_E
	/* 9   */ KEY_F,          // SDL_SCANCODE_F
	/* 10  */ KEY_G,          // SDL_SCANCODE_G
	/* 11  */ KEY_H,          // SDL_SCANCODE_H
	/* 12  */ KEY_I,          // SDL_SCANCODE_I
	/* 13  */ KEY_J,          // SDL_SCANCODE_J
	/* 14  */ KEY_K,          // SDL_SCANCODE_K
	/* 15  */ KEY_L,          // SDL_SCANCODE_L
	/* 16  */ KEY_M,          // SDL_SCANCODE_M
	/* 17  */ KEY_N,          // SDL_SCANCODE_N
	/* 18  */ KEY_O,          // SDL_SCANCODE_O
	/* 19  */ KEY_P,          // SDL_SCANCODE_P
	/* 20  */ KEY_Q,          // SDL_SCANCODE_Q
	/* 21  */ KEY_R,          // SDL_SCANCODE_R
	/* 22  */ KEY_S,          // SDL_SCANCODE_S
	/* 23  */ KEY_T,          // SDL_SCANCODE_T
	/* 24  */ KEY_U,          // SDL_SCANCODE_U
	/* 25  */ KEY_V,          // SDL_SCANCODE_V
	/* 26  */ KEY_W,          // SDL_SCANCODE_W
	/* 27  */ KEY_X,          // SDL_SCANCODE_X
	/* 28  */ KEY_Y,          // SDL_SCANCODE_Y
	/* 29  */ KEY_Z,          // SDL_SCANCODE_Z
	/* 30  */ KEY_1,          // SDL_SCANCODE_1
	/* 31  */ KEY_2,          // SDL_SCANCODE_2
	/* 32  */ KEY_3,          // SDL_SCANCODE_3
	/* 33  */ KEY_4,          // SDL_SCANCODE_4
	/* 34  */ KEY_5,          // SDL_SCANCODE_5
	/* 35  */ KEY_6,          // SDL_SCANCODE_6
	/* 36  */ KEY_7,          // SDL_SCANCODE_7
	/* 37  */ KEY_8,          // SDL_SCANCODE_8
	/* 38  */ KEY_9,          // SDL_SCANCODE_9
	/* 39  */ KEY_0,          // SDL_SCANCODE_0
	/* 40  */ KEY_ENTER,      // SDL_SCANCODE_RETURN
	/* 41  */ KEY_ESC,        // SDL_SCANCODE_ESCAPE
	/* 42  */ KEY_BACKSPACE,  // SDL_SCANCODE_BACKSPACE
	/* 43  */ KEY_TAB,        // SDL_SCANCODE_TAB
	/* 44  */ KEY_SPACE,      // SDL_SCANCODE_SPACE
	/* 45  */ KEY_MINUS,      // SDL_SCANCODE_MINUS
	/* 46  */ KEY_EQUAL,      // SDL_SCANCODE_EQUALS
	/* 47  */ KEY_LBRACKET,   // SDL_SCANCODE_LEFTBRACKET
	/* 48  */ KEY_RBRACKET,   // SDL_SCANCODE_RIGHTBRACKET
	/* 49  */ KEY_BACKSLASH,  // SDL_SCANCODE_BACKSLASH
	/* 50  */ KEY_BACKSLASH,  // SDL_SCANCODE_NONUSHASH
	/* 51  */ KEY_SEMICOLON,  // SDL_SCANCODE_SEMICOLON
	/* 52  */ KEY_APOSTROPHE, // SDL_SCANCODE_APOSTROPHE
	/* 53  */ KEY_TICK,       // SDL_SCANCODE_GRAVE
	/* 54  */ KEY_COMMA,      // SDL_SCANCODE_COMMA
	/* 55  */ KEY_PERIOD,     // SDL_SCANCODE_PERIOD
	/* 56  */ KEY_SLASH,      // SDL_SCANCODE_SLASH
	/* 57  */ KEY_CAPS,       // SDL_SCANCODE_CAPSLOCK
	/* 58  */ KEY_F1,         // SDL_SCANCODE_F1
	/* 59  */ KEY_F2,         // SDL_SCANCODE_F2
	/* 60  */ KEY_F3,         // SDL_SCANCODE_F3
	/* 61  */ KEY_F4,         // SDL_SCANCODE_F4
	/* 62  */ KEY_F5,         // SDL_SCANCODE_F5
	/* 63  */ KEY_F6,         // SDL_SCANCODE_F6
	/* 64  */ KEY_F7,         // SDL_SCANCODE_F7
	/* 65  */ KEY_F8,         // SDL_SCANCODE_F8
	/* 66  */ KEY_F9,         // SDL_SCANCODE_F9
	/* 67  */ KEY_F10,        // SDL_SCANCODE_F10
	/* 68  */ KEY_F11,        // SDL_SCANCODE_F11
	/* 69  */ KEY_F12,        // SDL_SCANCODE_F12
	/* 70  */ KEY_SYSREQ,     // SDL_SCANCODE_PRINTSCREEN
	/* 71  */ KEY_SCROLL,     // SDL_SCANCODE_SCROLLLOCK
	/* 72  */ KEY_NONE,       // SDL_SCANCODE_PAUSE
	/* 73  */ KEY_INS,        // SDL_SCANCODE_INSERT
	/* 74  */ KEY_HOME,       // SDL_SCANCODE_HOME
	/* 75  */ KEY_PGUP,       // SDL_SCANCODE_PAGEUP
	/* 76  */ KEY_DEL,        // SDL_SCANCODE_DELETE
	/* 77  */ KEY_END,        // SDL_SCANCODE_END
	/* 78  */ KEY_PGDN,       // SDL_SCANCODE_PAGEDOWN
	/* 79  */ KEY_RIGHT,      // SDL_SCANCODE_RIGHT
	/* 80  */ KEY_LEFT,       // SDL_SCANCODE_LEFT
	/* 81  */ KEY_DOWN,       // SDL_SCANCODE_DOWN
	/* 82  */ KEY_UP,         // SDL_SCANCODE_UP
	/* 83  */ KEY_NUM,        // SDL_SCANCODE_NUMLOCKCLEAR
	/* 84  */ KEY_KPSLASH,    // SDL_SCANCODE_KP_DIVIDE
	/* 85  */ KEY_KPSTAR,     // SDL_SCANCODE_KP_MULTIPLY
	/* 86  */ KEY_KPMINUS,    // SDL_SCANCODE_KP_MINUS
	/* 87  */ KEY_KPPLUS,     // SDL_SCANCODE_KP_PLUS
	/* 88  */ KEY_KPENTER,    // SDL_SCANCODE_KP_ENTER
	/* 89  */ KEY_KP1,        // SDL_SCANCODE_KP_1
	/* 90  */ KEY_KP2,        // SDL_SCANCODE_KP_2
	/* 91  */ KEY_KP3,        // SDL_SCANCODE_KP_3
	/* 92  */ KEY_KP4,        // SDL_SCANCODE_KP_4
	/* 93  */ KEY_KP5,        // SDL_SCANCODE_KP_5
	/* 94  */ KEY_KP6,        // SDL_SCANCODE_KP_6
	/* 95  */ KEY_KP7,        // SDL_SCANCODE_KP_7
	/* 96  */ KEY_KP8,        // SDL_SCANCODE_KP_8
	/* 97  */ KEY_KP9,        // SDL_SCANCODE_KP_9
	/* 98  */ KEY_KP0,        // SDL_SCANCODE_KP_0
	/* 99  */ KEY_KPDEL,      // SDL_SCANCODE_KP_PERIOD
	/* 100 */ KEY_102,        // SDL_SCANCODE_NONUSBACKSLASH
	/* 101..134 */
	KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE,
	KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE,
	KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE,
	KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE,
	KEY_NONE, KEY_NONE,
	/* 135 */ KEY_NONE,       // SDL_SCANCODE_INTERNATIONAL1
	/* 136 */ KEY_KANA,       // SDL_SCANCODE_INTERNATIONAL2
	/* 137 */ KEY_YEN,        // SDL_SCANCODE_INTERNATIONAL3
	/* 138 */ KEY_CONVERT,    // SDL_SCANCODE_INTERNATIONAL4
	/* 139 */ KEY_NOCONVERT,  // SDL_SCANCODE_INTERNATIONAL5
	/* 140..223 */
	KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE,
	KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE,
	KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE,
	KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE,
	KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE,
	KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE,
	KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE,
	KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE,
	KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE,
	KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE,
	KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE,
	/* 224 */ KEY_LCTRL,      // SDL_SCANCODE_LCTRL
	/* 225 */ KEY_LSHIFT,     // SDL_SCANCODE_LSHIFT
	/* 226 */ KEY_LALT,       // SDL_SCANCODE_LALT
	/* 227 */ KEY_NONE,       // SDL_SCANCODE_LGUI
	/* 228 */ KEY_RCTRL,      // SDL_SCANCODE_RCTRL
	/* 229 */ KEY_RSHIFT,     // SDL_SCANCODE_RSHIFT
	/* 230 */ KEY_RALT,       // SDL_SCANCODE_RALT
	/* 231..255 */
	KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE,
	KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE,
	KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE,
	KEY_NONE
};

#if defined(CNC_HAVE_SDL3) || defined(CNC_HAVE_SDL2)
static_assert( SDL_SCANCODE_A == 4, "SDL scancode table alignment mismatch" );
static_assert( SDL_SCANCODE_RETURN == 40, "SDL scancode table alignment mismatch" );
static_assert( SDL_SCANCODE_ESCAPE == 41, "SDL scancode table alignment mismatch" );
static_assert( SDL_SCANCODE_F1 == 58, "SDL scancode table alignment mismatch" );
static_assert( SDL_SCANCODE_UP == 82, "SDL scancode table alignment mismatch" );
static_assert( SDL_SCANCODE_LCTRL == 224, "SDL scancode table alignment mismatch" );
static_assert( SDL_SCANCODE_RALT == 230, "SDL scancode table alignment mismatch" );
#endif

} // namespace

//=============================================================================
// SDLKeyboard
//=============================================================================

SDLKeyboard::SDLKeyboard( void )
: m_head( 0 ),
  m_tail( 0 ),
  m_count( 0 ),
  m_nextSequence( 1 ),
  m_polledThisUpdate( 0 ),
  m_capsLockState( FALSE )
{
	std::memset( m_eventQueue, 0, sizeof( m_eventQueue ) );

	if ( getCapsState() )
	{
		m_modifiers |= KEY_STATE_CAPSLOCK;
	}
	else
	{
		m_modifiers &= ~KEY_STATE_CAPSLOCK;
	}
}

SDLKeyboard::~SDLKeyboard( void )
{
	if ( TheSDLKeyboard == this )
	{
		TheSDLKeyboard = NULL;
	}
}

void SDLKeyboard::init( void )
{
	Keyboard::init();
	clearEventQueue();
	m_polledThisUpdate = 0;

	if ( getCapsState() )
	{
		m_modifiers |= KEY_STATE_CAPSLOCK;
	}
	else
	{
		m_modifiers &= ~KEY_STATE_CAPSLOCK;
	}
}

void SDLKeyboard::reset( void )
{
	Keyboard::reset();
	clearEventQueue();
	m_polledThisUpdate = 0;
}

void SDLKeyboard::update( void )
{
	m_polledThisUpdate = 0;
	Keyboard::update();
}

Bool SDLKeyboard::getCapsState( void )
{
#if defined(CNC_HAVE_SDL3)
	if ( SDL_WasInit( SDL_INIT_VIDEO ) != 0 )
	{
		return ( SDL_GetModState() & SDL_KMOD_CAPS ) != 0 ? TRUE : FALSE;
	}
#elif defined(CNC_HAVE_SDL2)
	if ( SDL_WasInit( SDL_INIT_VIDEO ) != 0 )
	{
		return ( SDL_GetModState() & KMOD_CAPS ) != 0 ? TRUE : FALSE;
	}
#endif
	return m_capsLockState;
}

UnsignedByte SDLKeyboard::translateSDLScancode( Int sdlScancode )
{
	if ( sdlScancode < 0 || sdlScancode >= 256 )
		return KEY_NONE;
	return kUsbHidToKeyDef[ sdlScancode ];
}

void SDLKeyboard::pushKeyEvent( UnsignedByte key, Bool pressed )
{
	if ( key == KEY_NONE )
		return;

	if ( key == KEY_CAPS && pressed )
	{
		m_capsLockState = m_capsLockState ? FALSE : TRUE;
	}

	if ( m_count >= EVENT_BUFFER_SIZE )
		return;

	m_eventQueue[ m_tail ].key = key;
	m_eventQueue[ m_tail ].pressed = pressed;
	m_eventQueue[ m_tail ].sequence = m_nextSequence++;
	m_tail = ( m_tail + 1 ) % EVENT_BUFFER_SIZE;
	m_count++;
}

void SDLKeyboard::pushFocusLost( void )
{
	if ( m_count >= EVENT_BUFFER_SIZE )
		return;

	m_eventQueue[ m_tail ].key = KEY_LOST;
	m_eventQueue[ m_tail ].pressed = FALSE;
	m_eventQueue[ m_tail ].sequence = m_nextSequence++;
	m_tail = ( m_tail + 1 ) % EVENT_BUFFER_SIZE;
	m_count++;
}

void SDLKeyboard::clearEventQueue( void )
{
	std::memset( m_eventQueue, 0, sizeof( m_eventQueue ) );
	m_head = 0;
	m_tail = 0;
	m_count = 0;
}

void SDLKeyboard::getKey( KeyboardIO *key )
{
	if ( !key )
		return;

	key->key = KEY_NONE;
	key->status = KeyboardIO::STATUS_UNUSED;
	key->state = KEY_STATE_NONE;
	key->sequence = 0;

	// Cap drained events per update so Keyboard::m_keys[NUM_KEYS] always has room for KEY_NONE.
	if ( m_count == 0 || m_polledThisUpdate >= ( Keyboard::NUM_KEYS - 1 ) )
		return;

	const QueuedKeyEvent ev = m_eventQueue[ m_head ];
	m_head = ( m_head + 1 ) % EVENT_BUFFER_SIZE;
	m_count--;
	m_polledThisUpdate++;

	if ( ev.key == KEY_LOST )
	{
		key->key = KEY_LOST;
		return;
	}

	key->key = ev.key;
	key->state = ev.pressed ? KEY_STATE_DOWN : KEY_STATE_UP;
	key->status = KeyboardIO::STATUS_UNUSED;
	key->sequence = ev.sequence;
}

#if defined(CNC_HAVE_SDL3)
void SDLKeyboard::handleSDLEvent( const SDL_Event &event )
{
	if ( event.type != SDL_EVENT_KEY_DOWN && event.type != SDL_EVENT_KEY_UP )
		return;
	if ( event.key.repeat )
		return;

	const UnsignedByte key = translateSDLScancode( static_cast<Int>( event.key.scancode ) );
	if ( key != KEY_NONE )
	{
		pushKeyEvent( key, event.type == SDL_EVENT_KEY_DOWN ? TRUE : FALSE );
	}
}
#elif defined(CNC_HAVE_SDL2)
void SDLKeyboard::handleSDLEvent( const SDL_Event &event )
{
	if ( event.type != SDL_KEYDOWN && event.type != SDL_KEYUP )
		return;
	if ( event.key.repeat != 0 )
		return;

	const UnsignedByte key = translateSDLScancode( static_cast<Int>( event.key.keysym.scancode ) );
	if ( key != KEY_NONE )
	{
		pushKeyEvent( key, event.type == SDL_KEYDOWN ? TRUE : FALSE );
	}
}
#endif
