/*
Copyright (C) 2014 SiPlus, Chasseur de bots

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

// pas de presse-papiers dans le casque (il faudrait du code Java)

#include "android_sys.h"

char *Sys_GetClipboardData( bool primary ) {
	return NULL;
}

bool Sys_SetClipboardData( const char *data ) {
	return false;
}

void Sys_FreeClipboardData( char *data ) {
}
