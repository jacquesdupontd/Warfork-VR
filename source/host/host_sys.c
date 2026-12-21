/*
 * Warfork VR - hôte de test sur Mac : le même client VR qu'au Quest, face au runtime OpenXR simulé
 * Port0r HeadlessXR (OpenGL ES par ANGLE). Pas de fenêtre ni de clavier : la tête et les manettes
 * viennent du script HeadlessXR (CV_SCRIPT). Build et lancement : tools/build_host.sh, tools/run_host.sh.
 */

#include <signal.h>
#include <stdlib.h>
#include <unistd.h>

#include "../client/client.h"
#include "../client/vr/vr_client.h"

unsigned sys_frame_time;
cvar_t *nostdout;
bool nostdout_backup_val = false;

static volatile sig_atomic_t host_quit;

static void Host_Signal( int sig ) {
	host_quit = 1;
}

void Sys_Error( const char *format, ... ) {
	va_list argptr;
	char string[1024];

	va_start( argptr, format );
	Q_vsnprintfz( string, sizeof( string ), format, argptr );
	va_end( argptr );
	fprintf( stderr, "Sys_Error: %s\n", string );
	_exit( 1 );
}

void Sys_Quit( void ) {
	nostdout = NULL;
	VR_Shutdown();
	Qcommon_Shutdown();
	exit( 0 );
}

void Sys_Init( void ) {}
void Sys_InitDynvars( void ) {}
void Sys_AppActivate( void ) {}
const char *Sys_GetPreferredLanguage( void ) { return "en"; }
bool Sys_IsBrowserAvailable( void ) { return false; }
void Sys_OpenURLInBrowser( const char *url ) {}
void Sys_SendKeyEvents( void ) { sys_frame_time = Sys_Milliseconds(); }
void Sys_Sleep( unsigned int millis ) { usleep( millis * 1000 ); }
void *Sys_AcquireWakeLock( void ) { return NULL; }
void Sys_ReleaseWakeLock( void *wl ) {}
int Sys_GetCurrentProcessId( void ) { return getpid(); }

char *Sys_GetClipboardData( bool primary ) { return NULL; }
bool Sys_SetClipboardData( const char *data ) { return false; }
void Sys_FreeClipboardData( char *data ) {}

/* vidéo : un seul mode, la couche 2D (HUD, menus), comme au casque */
void VID_EnableAltTab( bool enable ) {}
void VID_EnableWinKeys( bool enable ) {}
void VID_FlashWindow( int count ) {}
bool VID_GetDefaultMode( int *width, int *height ) {
	*width = 1920;
	*height = 1080;
	return true;
}
unsigned int VID_GetSysModes( vidmode_t *modes ) {
	if( modes ) {
		VID_GetDefaultMode( &modes[0].width, &modes[0].height );
	}
	return 1;
}
void *VID_GetWindowHandle( void ) { return NULL; }
void VID_UpdateWindowPosAndSize( int x, int y ) {}
float VID_GetPixelRatio( void ) { return VR_UiScale(); }

rserr_t VID_Sys_Init( const char *applicationName, const char *screenshotsPrefix, int startupColor,
					  const int *iconXPM, void *parentWindow, bool verbose ) {
	rserr_t res = RF_Init( applicationName, screenshotsPrefix, startupColor, 0, iconXPM, NULL, NULL, NULL, verbose );

	if( res == rserr_ok ) {
		VID_AppActivate( true, false );
	}
	return res;
}

int main( int argc, char **argv ) {
	unsigned int oldtime, newtime;

	signal( SIGINT, Host_Signal );
	signal( SIGTERM, Host_Signal );
	signal( SIGPIPE, SIG_IGN );

	VR_Host_Init();
	Qcommon_Init( argc, argv );

	oldtime = Sys_Milliseconds();
	for( ;; ) {
		if( host_quit ) {
			Com_Quit();
		}
		VR_PollEvents();
		if( !VR_SessionRunning() ) {
			Sys_Sleep( 10 );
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
