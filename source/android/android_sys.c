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

// android_sys.c -- point d'entrée Quest : NativeActivity sans Java, boucle rythmée par OpenXR

#include "android_sys.h"
#include "../client/vr/vr_client.h"

#include <ctype.h>
#include <dirent.h>
#include <signal.h>
#include <unistd.h>
#include <sys/stat.h>
#include <android/log.h>
#include <android/window.h>
#include <linux/limits.h>

#define ANDROID_MAX_ARGS 50 // MAX_NUM_ARGVS de common.c

unsigned sys_frame_time;

struct android_app *sys_android_app;

char sys_android_internalDataPath[PATH_MAX];

// vrai entre Qcommon_Init et Qcommon_Shutdown : les événements peuvent toucher au moteur
static bool sys_android_engineRunning;

static void Sys_Android_OnAppCmd( struct android_app *app, int32_t cmd ) {
	if( !sys_android_engineRunning ) {
		return;
	}

	CL_Sys_Android_OnAppCmd( app, cmd );

	// le système peut tuer l'application arrêtée sans prévenir : on sauve les réglages
	if( cmd == APP_CMD_STOP ) {
		Cbuf_ExecuteText( EXEC_APPEND, "writeconfig config.cfg\n" );
	}
}

static int32_t Sys_Android_OnInputEvent( struct android_app *app, AInputEvent *event ) {
	// BACK fermerait l'activité ; les manettes passent par OpenXR
	return AInputEvent_getType( event ) == AINPUT_EVENT_TYPE_KEY && AKeyEvent_getKeyCode( event ) == AKEYCODE_BACK;
}

static void Sys_Android_PollEvents( int timeoutMillis ) {
	int events;
	struct android_poll_source *source;

	while( ALooper_pollOnce( timeoutMillis, NULL, &events, ( void ** )&source ) >= 0 ) {
		if( source ) {
			source->process( sys_android_app, source );
		}
		timeoutMillis = 0;
	}
}

void Sys_Error( const char *format, ... ) {
	va_list argptr;
	char string[1024];

	va_start( argptr, format );
	Q_vsnprintfz( string, sizeof( string ), format, argptr );
	va_end( argptr );

	__android_log_write( ANDROID_LOG_ERROR, APPLICATION, string );

	_exit( 1 );
}

void Sys_Init( void ) {
}

void Sys_InitDynvars( void ) {
}

void Sys_AppActivate( void ) {
}

const char *Sys_GetPreferredLanguage( void ) {
	static char lang[6];

	memset( lang, 0, sizeof( lang ) );
	AConfiguration_getLanguage( sys_android_app->config, lang );
	if( !lang[0] ) {
		return "en";
	}
	AConfiguration_getCountry( sys_android_app->config, lang + 3 );
	if( lang[3] ) {
		lang[2] = '_';
	}

	return Q_strlwr( lang );
}

bool Sys_IsBrowserAvailable( void ) {
	return false;
}

void Sys_OpenURLInBrowser( const char *url ) {
}

void Sys_SendKeyEvents( void ) {
	sys_frame_time = Sys_Milliseconds();
}

void Sys_Sleep( unsigned int millis ) {
	usleep( millis * 1000 );
}

void *Sys_AcquireWakeLock( void ) {
	return NULL; // AWINDOW_FLAG_KEEP_SCREEN_ON suffit
}

void Sys_ReleaseWakeLock( void *wl ) {
}

int Sys_GetCurrentProcessId( void ) {
	return getpid();
}

void Sys_Quit( void ) {
	sys_android_engineRunning = false;

	VR_Shutdown();
	Qcommon_Shutdown();

	if( !sys_android_app->destroyRequested ) {
		int i;

		// laisser Android détruire l'activité avant de terminer le processus
		ANativeActivity_finish( sys_android_app->activity );
		for( i = 0; i < 100 && !sys_android_app->destroyRequested; i++ ) {
			Sys_Android_PollEvents( 20 );
		}
	}

	// les statiques du moteur ne survivent pas à une relance dans le même processus
	_exit( 0 );
}

/*
* Sys_Android_ReadArgs
*
* Arguments par défaut puis contenu de files/cmdline.txt (guillemets acceptés), qui les remplace.
* Le tampon reste modifiable : COM_ClearArgv écrit dedans.
*/
static int Sys_Android_ReadArgs( char **argv, int maxArgs ) {
	static char buf[8192] = "warfork +set r_multithreading 0 +set cl_maxfps 0\n";
	size_t len = strlen( buf );
	int argc = 0;
	char *p;
	FILE *f;

	f = fopen( "cmdline.txt", "r" );
	if( f ) {
		len += fread( buf + len, 1, sizeof( buf ) - 1 - len, f );
		fclose( f );
	}
	buf[len] = '\0';

	for( p = buf; *p && argc < maxArgs; ) {
		char quote;

		while( isspace( (unsigned char)*p ) ) {
			p++;
		}
		if( !*p ) {
			break;
		}
		quote = ( *p == '"' ) ? *p++ : '\0';
		argv[argc++] = p;
		while( *p && ( quote ? *p != quote : !isspace( (unsigned char)*p ) ) ) {
			p++;
		}
		if( *p ) {
			*p++ = '\0';
		}
	}

	return argc;
}

// sans pk3 (premier lancement avant tools/deploy.sh), ne pas démarrer : le moteur écrirait un
// config.cfg sans les touches par défaut. Version tout-en-un : les pk3 sont dans l'APK.
static bool Sys_Android_HasGameData( void ) {
	DIR *dir = opendir( "basewf" );
	struct dirent *d;
	bool found = false;

	if( !dir ) {
		return false;
	}
	while( !found && ( d = readdir( dir ) ) != NULL ) {
		const char *ext = strrchr( d->d_name, '.' );
		found = ext && !Q_stricmp( ext, ".pk3" );
	}
	closedir( dir );

	return found || Sys_Android_APKHasGameData();
}

static void Sys_Android_SetDirectories( struct android_app *app ) {
	const char *external = app->activity->externalDataPath;
	char path[PATH_MAX];

	Q_snprintfz( path, sizeof( path ), "%s/..", app->activity->internalDataPath );
	if( !realpath( path, sys_android_internalDataPath ) ) {
		Q_strncpyz( sys_android_internalDataPath, app->activity->internalDataPath, PATH_MAX );
	}

	// données du jeu : /sdcard/Android/data/<paquet>/files/basewf
	if( !external ) {
		Sys_Error( "No external storage" );
	}
	mkdir( external, 0770 );
	if( chdir( external ) ) {
		Sys_Error( "Failed to change working directory to %s", external );
	}
	mkdir( "basewf", 0770 ); // créé par l'application : elle doit pouvoir y écrire
}

void android_main( struct android_app *app ) {
	static char *argv[ANDROID_MAX_ARGS];
	unsigned oldtime, newtime;
	int argc, i;

	sys_android_app = app;
	app->onAppCmd = Sys_Android_OnAppCmd;
	app->onInputEvent = Sys_Android_OnInputEvent;
	ANativeActivity_setWindowFlags( app->activity, AWINDOW_FLAG_KEEP_SCREEN_ON, 0 );
	signal( SIGPIPE, SIG_IGN );

	// attendre la fenêtre, sans bloquer si le casque n'est pas porté
	for( i = 0; i < 150 && !app->window && !app->destroyRequested; i++ ) {
		Sys_Android_PollEvents( 20 );
	}
	if( app->destroyRequested ) {
		_exit( 0 );
	}

	Sys_Android_SetDirectories( app );
	if( !Sys_Android_HasGameData() ) {
		Sys_Error( "Game data missing in %s/basewf (tools/deploy.sh)", app->activity->externalDataPath );
	}
	argc = Sys_Android_ReadArgs( argv, ANDROID_MAX_ARGS );

	VR_Android_Init( app );
	Qcommon_Init( argc, argv );
	sys_android_engineRunning = true;

	oldtime = Sys_Milliseconds();
	for( ;; ) {
		Sys_Android_PollEvents( 0 );
		if( app->destroyRequested ) {
			Com_Quit();
		}

		VR_PollEvents();
		if( !VR_SessionRunning() ) {
			Sys_Sleep( 10 ); // casque retiré : rien ne cadence la boucle
		}

		VR_BeginFrame();

		while( ( newtime = Sys_Milliseconds() ) == oldtime ) {
			Sys_Sleep( 1 );
		}
		Qcommon_Frame( newtime - oldtime );
		oldtime = newtime;

		VR_EndFrame();
	}
}
