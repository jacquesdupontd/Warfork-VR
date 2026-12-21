/*
 * Warfork VR - interne au module OpenXR (vr_main.c, vr_input.c).
 */
#ifndef WF_VR_LOCAL_H
#define WF_VR_LOCAL_H

#include <math.h>
#include <string.h>
#include <unistd.h>
#ifdef __ANDROID__
#include <jni.h>
#endif
#include <EGL/egl.h>
#ifdef __ANDROID__
#include <android/log.h>
#include <android_native_app_glue.h>
#ifndef XR_USE_PLATFORM_ANDROID
#define XR_USE_PLATFORM_ANDROID
#endif
#else // hôte de test Mac (HeadlessXR)
#include <dlfcn.h>
#ifndef XR_USE_PLATFORM_EGL
#define XR_USE_PLATFORM_EGL
#endif
#endif
#ifndef XR_USE_GRAPHICS_API_OPENGL_ES
#define XR_USE_GRAPHICS_API_OPENGL_ES
#endif
#include <openxr/openxr.h>
#include <openxr/openxr_platform.h>

#include "../client.h"

#ifdef __ANDROID__
#define VRLOG( ... ) __android_log_print( ANDROID_LOG_INFO, "WarforkVR", __VA_ARGS__ )
#define VRERR( ... ) __android_log_print( ANDROID_LOG_ERROR, "WarforkVR", __VA_ARGS__ )
#else
#define VRLOG( ... ) ( fprintf( stderr, "WarforkVR: " __VA_ARGS__ ), fputc( '\n', stderr ) )
#define VRERR( ... ) ( fprintf( stderr, "WarforkVR ERREUR: " __VA_ARGS__ ), fputc( '\n', stderr ) )
#endif

#define VR_PI 3.14159265358979f

static inline bool VR_Check( XrResult r, const char *what )
{
	if( XR_SUCCEEDED( r ) )
		return true;
	VRERR( "%s : erreur %d", what, (int)r );
	return false;
}

/* v' = q * v */
static inline XrVector3f VR_Rotate( XrQuaternionf q, float x, float y, float z )
{
	float tx = 2 * ( q.y * z - q.z * y );
	float ty = 2 * ( q.z * x - q.x * z );
	float tz = 2 * ( q.x * y - q.y * x );
	XrVector3f r = {
		x + q.w * tx + q.y * tz - q.z * ty,
		y + q.w * ty + q.z * tx - q.x * tz,
		z + q.w * tz + q.x * ty - q.y * tx
	};
	return r;
}

/* lacet OpenXR (autour de +y) de la direction regardée, stable même quand on regarde en bas ou en haut */
static inline float VR_Yaw( XrQuaternionf q )
{
	XrVector3f f = VR_Rotate( q, 0, 0, -1 );
	if( f.x * f.x + f.z * f.z < 0.1f ) {
		XrVector3f u = VR_Rotate( q, 0, 1, 0 );
		float s = f.y < 0 ? 1.0f : -1.0f;
		f.x = u.x * s;
		f.z = u.z * s;
	}
	return atan2f( -f.x, -f.z );
}

/* vr_main.c */
bool VR_HudRay( const XrPosef *aim, float *u, float *v );  /* rayon -> quad du HUD, u,v dans [0,1] */
void VR_Recenter( void );
void VR_DisplayDefaults( void );  /* configs exécutés : casque et réglages d'affichage (une fois) */

/* vr_input.c */
bool VR_InputInit( XrInstance instance );
bool VR_InputAttach( XrInstance instance, XrSession session );
void VR_InputDetach( void );
void VR_InputSync( XrSession session, XrSpace space, XrTime time );
void VR_InputClear( void );
void VR_InputPoses( XrPosef *aim, bool *aimValid, XrPosef *grip, bool *gripValid, XrPosef *left, bool *leftValid );
void VR_InputShutdown( void );

#endif
