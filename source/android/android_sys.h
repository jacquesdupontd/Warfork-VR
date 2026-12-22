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

#ifndef ANDROID_SYS_H
#define ANDROID_SYS_H

#include "../qcommon/qcommon.h"
#include <android_native_app_glue.h>

// application native_app_glue (NativeActivity, étendue par WarforkActivity.java pour le clavier)
extern struct android_app *sys_android_app;

// racine du stockage interne de l'application (cache)
extern char sys_android_internalDataPath[];

// vrai si l'APK porte basewf/*.pk3 (version tout-en-un, android_vfs.c)
bool Sys_Android_APKHasGameData( void );

/**
 * Returns the time since the boot, in the SystemClock.uptimeMillis time base.
 *
 * @return microseconds since the boot
 */
uint64_t Sys_Android_Microseconds( void );

/**
 * Handles Native App Glue commands on the client side.
 *
 * @param app the Native App Glue app
 * @param cmd the command
 */
void CL_Sys_Android_OnAppCmd( struct android_app *app, int32_t cmd );

/**
 * Attaches the refresh module to an Android window.
 *
 * @param window the Android native window
 */
void VID_Android_SetWindow( ANativeWindow *window );

#endif // ANDROID_SYS_H
