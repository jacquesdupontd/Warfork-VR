/*
Copyright (C) 2015 SiPlus, Chasseur de bots

This program is free software; you can redistribute it and/or
modify it under the terms of the GNU General Public License
as published by the Free Software Foundation; either version 2
of the License, or (at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.

See the GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program; if not, write to the Free Software
Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA  02111-1307, USA.

*/

// android_input.c -- les entrées viennent des manettes OpenXR (source/client/vr)

#include "android_sys.h"
#include "../client/client.h"
#include "../client/vr/vr_client.h"

cvar_t *in_grabinconsole;

void IN_Init( void ) {
	in_grabinconsole = Cvar_Get( "in_grabinconsole", "0", CVAR_ARCHIVE );
}

void IN_Shutdown( void ) {
}

void IN_Restart( void ) {
	IN_Shutdown();
	IN_Init();
}

void IN_Commands( void ) {
	VR_Commands();
}

void IN_MouseMove( usercmd_t *cmd ) {
	VR_ApplyTurn( cl.viewangles, cls.realframetime );
}

void IN_GetThumbsticks( vec4_t sticks ) {
	if( !VR_GetThumbsticks( sticks ) ) {
		Vector4Set( sticks, 0.0f, 0.0f, 0.0f, 0.0f );
	}
}

void IN_Frame( void ) {
}

unsigned int IN_SupportedDevices( void ) {
	return IN_DEVICE_JOYSTICK;
}

void IN_ShowSoftKeyboard( bool show ) {
}

void IN_GetInputLanguage( char *dest, size_t size ) {
	if( size ) {
		dest[0] = '\0';
	}
}

void IN_IME_Enable( bool enable ) {
}

size_t IN_IME_GetComposition( char *str, size_t strSize, size_t *cursorPos, size_t *convStart, size_t *convLen ) {
	if( str && strSize ) {
		str[0] = '\0';
	}
	if( cursorPos ) {
		*cursorPos = 0;
	}
	if( convStart ) {
		*convStart = 0;
	}
	if( convLen ) {
		*convLen = 0;
	}
	return 0;
}

unsigned int IN_IME_GetCandidates( char * const *cands, size_t candSize, unsigned int maxCands, int *selected, int *firstKey ) {
	if( selected ) {
		*selected = -1;
	}
	if( firstKey ) {
		*firstKey = 1;
	}
	return 0;
}
