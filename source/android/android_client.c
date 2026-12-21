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

#include "android_sys.h"
#include "../client/client.h"

void CL_Sys_Init( void ) {
}

void CL_Sys_Shutdown( void ) {
}

void CL_Sys_Android_OnAppCmd( struct android_app *app, int32_t cmd ) {
	switch( cmd ) {
		case APP_CMD_INIT_WINDOW:
			VID_Android_SetWindow( app->window );
			break;
		case APP_CMD_TERM_WINDOW:
			VID_Android_SetWindow( NULL );
			break;
		case APP_CMD_RESUME:
			CL_SoundModule_Activate( true );
			break;
		case APP_CMD_PAUSE:
			CL_SoundModule_Activate( false );
			break;
	}
}
