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

// android_vid.c -- un seul mode vidéo : la couche 2D (HUD, menus, console) affichée par OpenXR.
// La taille de rendu des yeux est celle des swapchains, indépendante de ce mode.

#include "android_sys.h"
#include "../client/client.h"
#include "../client/vr/vr_client.h"

#define VID_ANDROID_HUD_WIDTH	1920
#define VID_ANDROID_HUD_HEIGHT	1080

void VID_EnableAltTab( bool enable ) {
}

void VID_EnableWinKeys( bool enable ) {
}

void VID_FlashWindow( int count ) {
}

bool VID_GetDefaultMode( int *width, int *height ) {
	*width = VID_ANDROID_HUD_WIDTH;
	*height = VID_ANDROID_HUD_HEIGHT;
	return true;
}

unsigned int VID_GetSysModes( vidmode_t *modes ) {
	if( modes ) {
		VID_GetDefaultMode( &modes[0].width, &modes[0].height );
	}
	return 1;
}

void *VID_GetWindowHandle( void ) {
	return NULL;
}

void VID_UpdateWindowPosAndSize( int x, int y ) {
}

float VID_GetPixelRatio( void ) {
	return VR_UiScale();
}

rserr_t VID_Sys_Init( const char *applicationName, const char *screenshotsPrefix, int startupColor,
					  const int *iconXPM, void *parentWindow, bool verbose ) {
	rserr_t res;

	res = RF_Init( applicationName, screenshotsPrefix, startupColor, 0, iconXPM,
				   NULL, NULL, sys_android_app->window, verbose );
	if( res == rserr_ok ) {
		VID_AppActivate( true, false ); // en VR, l'activité est à l'écran tant que le moteur tourne
	}

	return res;
}

void VID_Android_SetWindow( ANativeWindow *window ) {
	// la table du module de rendu est vide tant qu'il n'est pas chargé
	if( VID_RefreshIsActive() ) {
		RF_SetWindow( NULL, NULL, window );
	}
}
