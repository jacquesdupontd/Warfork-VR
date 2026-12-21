/*
Copyright (C) 2016 SiPlus, Warsow Development Team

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

#include "../ref_gl/r_local.h"
#include "egl_glw.h"

/*
 * Contexte OpenGL ES 3.2 sans fenêtre pour la VR : le rendu va dans les images de swapchain OpenXR,
 * la surface courante n'est qu'un petit pbuffer. Rien n'est jamais présenté par eglSwapBuffers,
 * xrWaitFrame (côté client) cadence les images.
 */

glwstate_t glw_state;

/*
** GLimp_BeginFrame
*/
void GLimp_BeginFrame( void ) {
}

/*
** GLimp_EndFrame
*/
void GLimp_EndFrame( void ) {
}

/*
** GLimp_Init
*/
int GLimp_Init( const char *applicationName, void *hinstance, void *wndproc, void *parenthWnd,
				int iconResource, const int *iconXPM ) {
	return true;
}

/*
** GLimp_Shutdown
*/
void GLimp_Shutdown( void ) {
	if( glw_state.display == EGL_NO_DISPLAY ) {
		return;
	}

	qeglMakeCurrent( glw_state.display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT );
	if( glw_state.context != EGL_NO_CONTEXT ) {
		qeglDestroyContext( glw_state.display, glw_state.context );
		glw_state.context = EGL_NO_CONTEXT;
	}
	if( glw_state.pbuffer != EGL_NO_SURFACE ) {
		qeglDestroySurface( glw_state.display, glw_state.pbuffer );
		glw_state.pbuffer = EGL_NO_SURFACE;
	}

	// pas d'eglTerminate : le runtime OpenXR partage l'affichage EGL par défaut
	glw_state.display = EGL_NO_DISPLAY;
}

/*
** GLimp_EGL_ChooseConfig
*/
static bool GLimp_EGL_ChooseConfig( void ) {
	static const int depthSizes[] = { 24, 16 };
	int i;

	for( i = 0; i < 2; i++ ) {
		const int attribs[] = {
			EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT_KHR,
			EGL_SURFACE_TYPE, EGL_PBUFFER_BIT,
			EGL_RED_SIZE, 8,
			EGL_GREEN_SIZE, 8,
			EGL_BLUE_SIZE, 8,
			EGL_ALPHA_SIZE, 8,
			EGL_DEPTH_SIZE, depthSizes[i],
			EGL_STENCIL_SIZE, depthSizes[i] == 24 ? 8 : 0,
			EGL_SAMPLES, 0,
			EGL_NONE
		};
		int numConfigs = 0;
		EGLConfig config = NULL;

		if( qeglChooseConfig( glw_state.display, attribs, &config, 1, &numConfigs ) && numConfigs ) {
			glw_state.config = config;
			return true;
		}
	}

	return false;
}

static EGLSurface GLimp_EGL_CreatePbufferSurface( void ) {
	const int pbufferAttribs[] = { EGL_WIDTH, 16, EGL_HEIGHT, 16, EGL_NONE };
	return qeglCreatePbufferSurface( glw_state.display, glw_state.config, pbufferAttribs );
}

static EGLContext GLimp_EGL_CreateContext( EGLContext share ) {
#ifdef __ANDROID__
	static const int minors[] = { 2 };
#else
	static const int minors[] = { 2, 1, 0 }; // ANGLE sur Metal s'arrête à ES 3.0
#endif
	EGLContext ctx = EGL_NO_CONTEXT;
	int i;

	for( i = 0; i < (int)( sizeof( minors ) / sizeof( minors[0] ) ) && ctx == EGL_NO_CONTEXT; i++ ) {
		const int contextAttribs[] = {
			EGL_CONTEXT_MAJOR_VERSION_KHR, 3,
			EGL_CONTEXT_MINOR_VERSION_KHR, minors[i],
			EGL_NONE
		};
		ctx = qeglCreateContext( glw_state.display, glw_state.config, share, contextAttribs );
	}
	return ctx;
}

static EGLDisplay GLimp_EGL_GetDisplay( void ) {
#ifdef __ANDROID__
	return qeglGetDisplay( EGL_DEFAULT_DISPLAY );
#else
	// hôte Mac : ANGLE sur Metal, demandé explicitement
	typedef EGLDisplay ( *getPlatformDisplay_t )( EGLenum platform, void *native, const EGLint *attribs );
	const EGLint attribs[] = { 0x3203 /* EGL_PLATFORM_ANGLE_TYPE_ANGLE */, 0x3489 /* METAL */, EGL_NONE };
	getPlatformDisplay_t get = (getPlatformDisplay_t)qeglGetProcAddress( "eglGetPlatformDisplayEXT" );

	return get ? get( 0x3202 /* EGL_PLATFORM_ANGLE_ANGLE */, EGL_DEFAULT_DISPLAY, attribs ) : EGL_NO_DISPLAY;
#endif
}

/*
** GLimp_InitGL
*/
static bool GLimp_InitGL( void ) {
	glw_state.display = GLimp_EGL_GetDisplay();
	if( glw_state.display == EGL_NO_DISPLAY ) {
		ri.Com_Printf( "GLimp_InitGL() - eglGetDisplay failed\n" );
		return false;
	}
	if( !qeglInitialize( glw_state.display, NULL, NULL ) ) {
		ri.Com_Printf( "GLimp_InitGL() - eglInitialize failed\n" );
		return false;
	}
	if( !GLimp_EGL_ChooseConfig() ) {
		ri.Com_Printf( "GLimp_InitGL() - no OpenGL ES 3 config\n" );
		return false;
	}

	glw_state.pbuffer = GLimp_EGL_CreatePbufferSurface();
	if( glw_state.pbuffer == EGL_NO_SURFACE ) {
		ri.Com_Printf( "GLimp_InitGL() - eglCreatePbufferSurface failed\n" );
		return false;
	}

	glw_state.context = GLimp_EGL_CreateContext( EGL_NO_CONTEXT );
	if( glw_state.context == EGL_NO_CONTEXT ) {
		ri.Com_Printf( "GLimp_InitGL() - eglCreateContext ES 3 failed (0x%x)\n", qeglGetError() );
		return false;
	}

	if( !qeglMakeCurrent( glw_state.display, glw_state.pbuffer, glw_state.pbuffer, glw_state.context ) ) {
		ri.Com_Printf( "GLimp_InitGL() - eglMakeCurrent failed (0x%x)\n", qeglGetError() );
		return false;
	}

	glConfig.stencilBits = r_stencilbits->integer >= 8 ? 8 : 0;
	ri.Cvar_ForceSet( "r_swapinterval_min", "0" );

	return true;
}

/*
** GLimp_SetMode
**
** width/height : taille de la couche 2D (HUD, menus), pas celle des yeux.
*/
rserr_t GLimp_SetMode( int x, int y, int width, int height, int displayFrequency, bool fullscreen, bool stereo ) {
	glConfig.width = width;
	glConfig.height = height;
	glConfig.fullScreen = fullscreen;

	// le contexte n'est jamais recréé : les objets GL et la session OpenXR en dépendent
	if( glw_state.context != EGL_NO_CONTEXT ) {
		return rserr_ok;
	}

	ri.Com_Printf( "Initializing OpenGL ES display\n" );

	if( !GLimp_InitGL() ) {
		ri.Com_Printf( "GLimp_SetMode() - GLimp_InitGL failed\n" );
		GLimp_Shutdown();
		return rserr_unknown;
	}

	return rserr_ok;
}

/*
** GLimp_SetFullscreenMode
*/
rserr_t GLimp_SetFullscreenMode( int displayFrequency, bool fullscreen ) {
	glConfig.fullScreen = fullscreen;
	return rserr_ok;
}

/*
** GLimp_SetWindow
**
** La fenêtre Android n'est pas utilisée.
*/
rserr_t GLimp_SetWindow( void *hinstance, void *wndproc, void *hWnd, bool *surfaceChangePending ) {
	if( surfaceChangePending ) {
		*surfaceChangePending = false;
	}
	return rserr_ok;
}

/*
** GLimp_AppActivate
*/
void GLimp_AppActivate( bool active, bool destroy ) {
}

/*
** GLimp_GetGammaRamp
*/
bool GLimp_GetGammaRamp( size_t stride, unsigned short *psize, unsigned short *ramp ) {
	return false;
}

/*
** GLimp_SetGammaRamp
*/
void GLimp_SetGammaRamp( size_t stride, unsigned short size, unsigned short *ramp ) {
}

/*
** GLimp_RenderingEnabled
*/
bool GLimp_RenderingEnabled( void ) {
	return true;
}

/*
** GLimp_SetSwapInterval
*/
void GLimp_SetSwapInterval( int swapInterval ) {
}

/*
** GLimp_EnableMultithreadedRendering
**
** Le rendu reste monofil sur Android (r_register.c).
*/
void GLimp_EnableMultithreadedRendering( bool enable ) {
}

/*
** GLimp_GetWindowSurface
*/
void *GLimp_GetWindowSurface( bool *renderable ) {
	if( renderable ) {
		*renderable = true;
	}
	return glw_state.pbuffer;
}

/*
** GLimp_UpdatePendingWindowSurface
*/
void GLimp_UpdatePendingWindowSurface( void ) {
}

/*
** GLimp_MakeCurrent
*/
bool GLimp_MakeCurrent( void *context, void *surface ) {
	return qeglMakeCurrent( glw_state.display, surface, surface, context ) ? true : false;
}

/*
** GLimp_SharedContext_Create
*/
bool GLimp_SharedContext_Create( void **context, void **surface ) {
	EGLSurface pbuffer = EGL_NO_SURFACE;
	EGLContext ctx;

	if( surface ) {
		pbuffer = GLimp_EGL_CreatePbufferSurface();
		if( pbuffer == EGL_NO_SURFACE ) {
			return false;
		}
	}

	ctx = GLimp_EGL_CreateContext( glw_state.context );
	if( ctx == EGL_NO_CONTEXT ) {
		if( pbuffer != EGL_NO_SURFACE ) {
			qeglDestroySurface( glw_state.display, pbuffer );
		}
		return false;
	}

	*context = ctx;
	if( surface ) {
		*surface = pbuffer;
	}
	return true;
}

/*
** GLimp_SharedContext_Destroy
*/
void GLimp_SharedContext_Destroy( void *context, void *surface ) {
	qeglDestroyContext( glw_state.display, context );
	if( surface ) {
		qeglDestroySurface( glw_state.display, surface );
	}
}
